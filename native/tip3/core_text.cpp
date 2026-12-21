#include "core_text.h"
#include "Protocol.h"

#include <inspectable.h>
#include <winstring.h>

#include <atomic>
#include <cstring>
#include <string>

using namespace WeaselFluent;

namespace WeaselFluent
{
bool Tip3Send(const KeyRequest& request, KeyResponse& response);
}

namespace
{
constexpr IID kFocusHandlerIid =
{ 0x45BE066D, 0xB478, 0x54AA, { 0x9A, 0xB3, 0xD4, 0x55, 0x70, 0x75, 0xB9, 0x0B } };
constexpr IID kKeyHandlerIid =
{ 0x704A3CA6, 0x4497, 0x5326, { 0x9E, 0x6F, 0x82, 0x60, 0x50, 0x5C, 0x76, 0x50 } };

struct EventToken { INT64 value; };
struct CompositionRange { INT32 start; INT32 length; };

template<typename Fn>
Fn Vtbl(void* object, size_t offset)
{
    if (!object) return nullptr;
    auto*** table = reinterpret_cast<void***>(object);
    if (!*table) return nullptr;
    return reinterpret_cast<Fn>((*table)[offset / sizeof(void*)]);
}

using ReleaseFn = ULONG(STDMETHODCALLTYPE*)(void*);
using GetEditBufferFn = HRESULT(STDMETHODCALLTYPE*)(void*, void**);
using AddFocusFn = HRESULT(STDMETHODCALLTYPE*)(void*, void*, EventToken*);
using AddKeyFn = HRESULT(STDMETHODCALLTYPE*)(void*, void*, EventToken*);
using PutHandledFn = HRESULT(STDMETHODCALLTYPE*)(void*, BYTE);
using GetKeyEventFn = HRESULT(STDMETHODCALLTYPE*)(void*, void**);
using GetVirtualKeyFn = HRESULT(STDMETHODCALLTYPE*)(void*, UINT32*);
using StartCompositionFn = HRESULT(STDMETHODCALLTYPE*)(void*, void**);
using UpdateTextFn = HRESULT(STDMETHODCALLTYPE*)(void*, CompositionRange, HSTRING);
using UpdateSelectionFn = HRESULT(STDMETHODCALLTYPE*)(void*, CompositionRange);
using CompleteFn = HRESULT(STDMETHODCALLTYPE*)(void*, INT);
using GetTextFn = HRESULT(STDMETHODCALLTYPE*)(void*, HSTRING*);

void ReleaseObj(void*& object)
{
    if (!object) return;
    if (auto release = Vtbl<ReleaseFn>(object, 0x10))
        release(object);
    object = nullptr;
}

HSTRING MakeHString(const std::wstring& text)
{
    HSTRING value = nullptr;
    WindowsCreateString(text.c_str(), static_cast<UINT32>(text.size()), &value);
    return value;
}

class Processor
{
public:
    explicit Processor(void* context) : context_(context)
    {
        if (context_)
        {
            auto addRef = Vtbl<ULONG(STDMETHODCALLTYPE*)(void*)>(context_, 0x08);
            if (addRef) addRef(context_);
        }
        sessionId_ = GetCurrentThreadId();
    }

    ~Processor()
    {
        ReleaseObj(composition_);
        ReleaseObj(editBuffer_);
        ReleaseObj(context_);
    }

    HRESULT Subscribe()
    {
        if (!context_) return E_POINTER;
        focusEntered_.owner = this;
        focusRemoved_.owner = this;
        keyDown_.owner = this;
        keyUp_.owner = this;
        HRESULT hr = S_OK;
        if (auto add = Vtbl<AddFocusFn>(context_, 0x48))
            hr = add(context_, &focusEntered_, &focusEnteredToken_);
        if (SUCCEEDED(hr))
        {
            if (auto add = Vtbl<AddFocusFn>(context_, 0x58))
                add(context_, &focusRemoved_, &focusRemovedToken_);
        }
        if (SUCCEEDED(hr))
        {
            if (auto add = Vtbl<AddKeyFn>(context_, 0x68))
                hr = add(context_, &keyDown_, &keyDownToken_);
        }
        if (SUCCEEDED(hr))
        {
            if (auto add = Vtbl<AddKeyFn>(context_, 0x78))
                add(context_, &keyUp_, &keyUpToken_);
        }
        return hr;
    }

    HRESULT OnFocus(bool entered)
    {
        focused_ = entered;
        KeyRequest req{};
        InitHeader(req.header, Command::FocusChanged, sizeof(req), GetTickCount64());
        req.structSize = sizeof(req) - sizeof(MessageHeader);
        req.sessionId = sessionId_;
        req.flags = entered ? RequestFlagFocused : RequestFlagNone;
        KeyResponse resp{};
        Tip3Send(req, resp);
        if (!entered)
        {
            ReleaseObj(composition_);
            composing_.clear();
        }
        return S_OK;
    }

    HRESULT OnKey(void* args, bool down)
    {
        if (!args) return E_POINTER;
        void* keyEvent = nullptr;
        if (auto get = Vtbl<GetKeyEventFn>(args, 0x30))
            get(args, &keyEvent);
        UINT32 vk = 0;
        if (keyEvent)
        {
            if (auto getVk = Vtbl<GetVirtualKeyFn>(keyEvent, 0x58))
                getVk(keyEvent, &vk);
            ReleaseObj(keyEvent);
        }
        if (vk == VK_PACKET)
        {
            BYTE state[256]{};
            WCHAR ch = 0;
            if (GetKeyboardState(state) && ToUnicode(VK_PACKET, 0, state, &ch, 1, 0) == 1)
            {
                if (ch == 0xF003) vk = VK_NEXT;
                else if (ch == 0xF004) vk = VK_PRIOR;
                else if (ch >= L'a' && ch <= L'z') vk = static_cast<UINT32>(ch - L'a' + L'A');
                else if (ch >= L'A' && ch <= L'Z') vk = ch;
                else if (ch >= L'0' && ch <= L'9') vk = ch;
                else if (ch == L' ') vk = VK_SPACE;
                else if (ch == L'\b') vk = VK_BACK;
                else if (ch == L'\r') vk = VK_RETURN;
            }
        }

        KeyRequest req{};
        InitHeader(req.header, Command::KeyEvent, sizeof(req), GetTickCount64());
        req.structSize = sizeof(req) - sizeof(MessageHeader);
        req.virtualKey = vk;
        req.sessionId = sessionId_;
        req.flags = down ? RequestFlagKeyDown : RequestFlagNone;
        KeyResponse resp{};
        const bool ok = Tip3Send(req, resp);
        if (!ok)
            return S_OK;

        if (down && (resp.flags & ResponseFlagHandled))
        {
            if (auto put = Vtbl<PutHandledFn>(args, 0x40))
                put(args, TRUE);
            Apply(resp);
        }
        return S_OK;
    }

private:
    struct FocusThunk
    {
        void* vtbl[4]{};
        Processor* owner = nullptr;
        std::atomic<ULONG> refs{ 1 };
        bool entered = true;
    };
    struct KeyThunk
    {
        void* vtbl[4]{};
        Processor* owner = nullptr;
        std::atomic<ULONG> refs{ 1 };
        bool down = true;
    };

    static HRESULT STDMETHODCALLTYPE Qi(void* self, REFIID iid, void** ppv)
    {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (iid == IID_IUnknown || iid == kFocusHandlerIid || iid == kKeyHandlerIid)
        {
            *ppv = self;
            AddRefThunk(self);
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    static ULONG STDMETHODCALLTYPE AddRefThunk(void* self)
    {
        auto* thunk = static_cast<FocusThunk*>(self);
        return thunk->refs.fetch_add(1) + 1;
    }
    static ULONG STDMETHODCALLTYPE ReleaseThunk(void* self)
    {
        auto* thunk = static_cast<FocusThunk*>(self);
        return thunk->refs.fetch_sub(1) - 1;
    }
    static HRESULT STDMETHODCALLTYPE FocusInvoke(void* self, void*, IInspectable*)
    {
        auto* thunk = static_cast<FocusThunk*>(self);
        return thunk->owner ? thunk->owner->OnFocus(thunk->entered) : S_OK;
    }
    static HRESULT STDMETHODCALLTYPE KeyInvoke(void* self, void*, void* args)
    {
        auto* thunk = static_cast<KeyThunk*>(self);
        return thunk->owner ? thunk->owner->OnKey(args, thunk->down) : S_OK;
    }

    void EnsureThunks()
    {
        static void* focusVtbl[4] = {
            reinterpret_cast<void*>(&Qi),
            reinterpret_cast<void*>(&AddRefThunk),
            reinterpret_cast<void*>(&ReleaseThunk),
            reinterpret_cast<void*>(&FocusInvoke),
        };
        static void* keyVtbl[4] = {
            reinterpret_cast<void*>(&Qi),
            reinterpret_cast<void*>(&AddRefThunk),
            reinterpret_cast<void*>(&ReleaseThunk),
            reinterpret_cast<void*>(&KeyInvoke),
        };
        focusEntered_.vtbl[0] = focusVtbl[0];
        std::memcpy(focusEntered_.vtbl, focusVtbl, sizeof(focusVtbl));
        std::memcpy(focusRemoved_.vtbl, focusVtbl, sizeof(focusVtbl));
        focusRemoved_.entered = false;
        std::memcpy(keyDown_.vtbl, keyVtbl, sizeof(keyVtbl));
        std::memcpy(keyUp_.vtbl, keyVtbl, sizeof(keyVtbl));
        keyUp_.down = false;
        focusEntered_.entered = true;
        keyDown_.down = true;
    }

    void Apply(const KeyResponse& resp)
    {
        EnsureEditBuffer();
        const auto action = static_cast<EditAction>(resp.action);
        if (action == EditAction::Rewrite || (resp.flags & ResponseFlagComposing))
        {
            if (!composition_)
                Start();
            Update(resp.preedit[0] ? resp.preedit : resp.text);
        }
        if ((resp.flags & ResponseFlagTextValid) && resp.text[0])
        {
            if (!composition_)
                Start();
            Update(resp.text);
            Complete(1);
        }
        else if (action == EditAction::Commit)
        {
            Complete(1);
        }
        else if (action == EditAction::Cancel)
        {
            Complete(2);
        }
    }

    void EnsureEditBuffer()
    {
        if (editBuffer_ || !context_) return;
        if (auto get = Vtbl<GetEditBufferFn>(context_, 0x40))
            get(context_, &editBuffer_);
    }

    void Start()
    {
        EnsureEditBuffer();
        if (!editBuffer_ || composition_) return;
        if (auto start = Vtbl<StartCompositionFn>(editBuffer_, 0x120))
            start(editBuffer_, &composition_);
    }

    void Update(const wchar_t* text)
    {
        if (!composition_ || !text) return;
        composing_ = text;
        HSTRING hs = MakeHString(composing_);
        CompositionRange range{ 0, 0 };
        if (auto getText = Vtbl<GetTextFn>(composition_, 0x30))
        {
            HSTRING old = nullptr;
            if (SUCCEEDED(getText(composition_, &old)) && old)
            {
                UINT32 len = 0;
                WindowsGetStringRawBuffer(old, &len);
                range.length = static_cast<INT32>(len);
                WindowsDeleteString(old);
            }
        }
        if (auto update = Vtbl<UpdateTextFn>(composition_, 0x78))
            update(composition_, range, hs);
        CompositionRange caret{ static_cast<INT32>(composing_.size()), 0 };
        if (auto sel = Vtbl<UpdateSelectionFn>(composition_, 0x70))
            sel(composition_, caret);
        WindowsDeleteString(hs);
    }

    void Complete(INT kind)
    {
        if (!composition_) return;
        if (auto complete = Vtbl<CompleteFn>(composition_, 0x40))
            complete(composition_, kind);
        ReleaseObj(composition_);
        composing_.clear();
    }

public:
    void InitThunks() { EnsureThunks(); }

private:
    void* context_ = nullptr;
    void* editBuffer_ = nullptr;
    void* composition_ = nullptr;
    std::uint64_t sessionId_ = 0;
    bool focused_ = false;
    std::wstring composing_;
    FocusThunk focusEntered_{};
    FocusThunk focusRemoved_{};
    KeyThunk keyDown_{};
    KeyThunk keyUp_{};
    EventToken focusEnteredToken_{};
    EventToken focusRemovedToken_{};
    EventToken keyDownToken_{};
    EventToken keyUpToken_{};
};

Processor* g_processor = nullptr;
}

HRESULT WeaselCoreTextProcessorCreate(void* context, unsigned long)
{
    if (!context) return E_POINTER;
    delete g_processor;
    g_processor = new Processor(context);
    g_processor->InitThunks();
    return g_processor->Subscribe();
}

void WeaselConfigureTextInputStateAdapter(void*)
{
}
