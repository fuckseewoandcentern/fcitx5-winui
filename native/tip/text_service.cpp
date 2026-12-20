#include "text_service.h"
#include "ipc_client.h"
#include "Protocol.h"

#include <vector>

using namespace WeaselFluent;

namespace
{
class CaretSession final : public ITfEditSession
{
public:
    CaretSession(ITfContext* context, RECT* rect) : context_(context), rect_(rect)
    {
        if (context_) context_->AddRef();
    }
    ~CaretSession()
    {
        if (context_) context_->Release();
    }
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_ITfEditSession)
        {
            *ppv = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref_); }
    STDMETHODIMP_(ULONG) Release() override
    {
        const ULONG n = InterlockedDecrement(&ref_);
        if (n == 0) delete this;
        return n;
    }
    STDMETHODIMP DoEditSession(TfEditCookie cookie) override
    {
        if (!context_ || !rect_) return E_FAIL;
        *rect_ = {};
        ITfContextView* view = nullptr;
        if (SUCCEEDED(context_->GetActiveView(&view)) && view)
        {
            TF_SELECTION sel{};
            ULONG fetched = 0;
            if (SUCCEEDED(context_->GetSelection(cookie, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) && fetched && sel.range)
            {
                BOOL clipped = FALSE;
                view->GetTextExt(cookie, sel.range, rect_, &clipped);
                sel.range->Release();
            }
            view->Release();
        }
        return S_OK;
    }

private:
    LONG ref_ = 1;
    ITfContext* context_ = nullptr;
    RECT* rect_ = nullptr;
};

class CommitSession final : public ITfEditSession
{
public:
    CommitSession(ITfContext* context, std::wstring text) : context_(context), text_(std::move(text))
    {
        if (context_) context_->AddRef();
    }
    ~CommitSession()
    {
        if (context_) context_->Release();
    }
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_ITfEditSession)
        {
            *ppv = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref_); }
    STDMETHODIMP_(ULONG) Release() override
    {
        const ULONG n = InterlockedDecrement(&ref_);
        if (n == 0) delete this;
        return n;
    }
    STDMETHODIMP DoEditSession(TfEditCookie cookie) override
    {
        if (!context_ || text_.empty()) return E_FAIL;
        ITfInsertAtSelection* insert = nullptr;
        if (SUCCEEDED(context_->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void**>(&insert))) && insert)
        {
            ITfRange* range = nullptr;
            const HRESULT hr = insert->InsertTextAtSelection(
                cookie, 0, text_.c_str(), static_cast<LONG>(text_.size()), &range);
            if (range) range->Release();
            insert->Release();
            if (SUCCEEDED(hr)) return S_OK;
        }
        TF_SELECTION sel{};
        ULONG fetched = 0;
        if (SUCCEEDED(context_->GetSelection(cookie, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) && fetched && sel.range)
        {
            const HRESULT hr = sel.range->SetText(cookie, 0, text_.c_str(), static_cast<LONG>(text_.size()));
            if (SUCCEEDED(hr))
            {
                sel.range->Collapse(cookie, TF_ANCHOR_END);
                context_->SetSelection(cookie, 1, &sel);
            }
            sel.range->Release();
            return hr;
        }
        return E_FAIL;
    }

private:
    LONG ref_ = 1;
    ITfContext* context_ = nullptr;
    std::wstring text_;
};

void SendUnicode(const std::wstring& text)
{
    std::vector<INPUT> inputs;
    inputs.reserve(text.size() * 2);
    for (wchar_t ch : text)
    {
        INPUT down{};
        down.type = INPUT_KEYBOARD;
        down.ki.wScan = ch;
        down.ki.dwFlags = KEYEVENTF_UNICODE;
        inputs.push_back(down);
        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        inputs.push_back(up);
    }
    if (!inputs.empty())
        SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}
}

TextService::TextService() { DllAddRef(); }
TextService::~TextService()
{
    Deactivate();
    DllRelease();
}

STDMETHODIMP TextService::QueryInterface(REFIID riid, void** ppv)
{
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_ITfTextInputProcessor || riid == IID_ITfTextInputProcessorEx)
        *ppv = static_cast<ITfTextInputProcessorEx*>(this);
    else if (riid == IID_ITfKeyEventSink)
        *ppv = static_cast<ITfKeyEventSink*>(this);
    else if (riid == IID_ITfThreadMgrEventSink)
        *ppv = static_cast<ITfThreadMgrEventSink*>(this);
    else if (riid == IID_ITfCompositionSink)
        *ppv = static_cast<ITfCompositionSink*>(this);
    if (*ppv)
    {
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) TextService::AddRef() { return InterlockedIncrement(&refCount_); }
STDMETHODIMP_(ULONG) TextService::Release()
{
    const ULONG n = InterlockedDecrement(&refCount_);
    if (n == 0) delete this;
    return n;
}

STDMETHODIMP TextService::Activate(ITfThreadMgr* threadMgr, TfClientId clientId)
{
    return ActivateEx(threadMgr, clientId, 0);
}

STDMETHODIMP TextService::ActivateEx(ITfThreadMgr* threadMgr, TfClientId clientId, DWORD)
{
    threadMgr_ = threadMgr;
    if (threadMgr_) threadMgr_->AddRef();
    clientId_ = clientId;
    InitSinks();
    EnsureHostRunning();

    KeyRequest req{};
    InitHeader(req.header, Command::Activate, sizeof(req), 1);
    req.structSize = sizeof(req) - sizeof(MessageHeader);
    req.sessionId = GetCurrentThreadId();
    KeyResponse resp{};
    SendRequest(req, resp);
    return S_OK;
}

STDMETHODIMP TextService::Deactivate()
{
    KeyRequest req{};
    InitHeader(req.header, Command::Deactivate, sizeof(req), 2);
    req.structSize = sizeof(req) - sizeof(MessageHeader);
    req.sessionId = GetCurrentThreadId();
    KeyResponse resp{};
    SendRequest(req, resp);

    UninitSinks();
    if (threadMgr_)
    {
        threadMgr_->Release();
        threadMgr_ = nullptr;
    }
    clientId_ = TF_CLIENTID_NULL;
    composing_ = false;
    return S_OK;
}

bool TextService::InitSinks()
{
    if (!threadMgr_) return false;
    ITfSource* source = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&source))) && source)
    {
        source->AdviseSink(IID_ITfThreadMgrEventSink, static_cast<ITfThreadMgrEventSink*>(this), &threadMgrCookie_);
        source->Release();
    }
    ITfKeystrokeMgr* keys = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&keys))) && keys)
    {
        keys->AdviseKeyEventSink(clientId_, static_cast<ITfKeyEventSink*>(this), TRUE);
        keys->Release();
    }
    return true;
}

void TextService::UninitSinks()
{
    if (!threadMgr_) return;
    if (threadMgrCookie_ != TF_INVALID_COOKIE)
    {
        ITfSource* source = nullptr;
        if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&source))) && source)
        {
            source->UnadviseSink(threadMgrCookie_);
            source->Release();
        }
        threadMgrCookie_ = TF_INVALID_COOKIE;
    }
    ITfKeystrokeMgr* keys = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&keys))) && keys)
    {
        keys->UnadviseKeyEventSink(clientId_);
        keys->Release();
    }
}

RECT TextService::QueryCaret(ITfContext* context)
{
    RECT rc{};
    if (context)
    {
        auto* session = new CaretSession(context, &rc);
        HRESULT sessionHr = S_OK;
        context->RequestEditSession(clientId_, session, TF_ES_SYNC | TF_ES_READ, &sessionHr);
        session->Release();
    }
    if (rc.right <= rc.left && rc.bottom <= rc.top)
    {
        GUITHREADINFO info{ sizeof(info) };
        HWND fg = GetForegroundWindow();
        if (fg && GetGUIThreadInfo(GetWindowThreadProcessId(fg, nullptr), &info) && info.hwndCaret)
        {
            POINT pt{ info.rcCaret.left, info.rcCaret.bottom };
            ClientToScreen(info.hwndCaret, &pt);
            rc.left = pt.x;
            rc.top = pt.y - 18;
            rc.right = pt.x + 2;
            rc.bottom = pt.y;
        }
    }
    return rc;
}

void TextService::Commit(ITfContext* context, const std::wstring& text)
{
    if (text.empty()) return;
    bool committed = false;
    if (context)
    {
        auto* session = new CommitSession(context, text);
        HRESULT sessionHr = S_OK;
        const HRESULT hr = context->RequestEditSession(clientId_, session, TF_ES_SYNC | TF_ES_READWRITE, &sessionHr);
        session->Release();
        committed = SUCCEEDED(hr) && SUCCEEDED(sessionHr);
    }
    if (!committed)
        SendUnicode(text);
}

bool TextService::ShouldEat(WPARAM wParam) const
{
    const DWORD vk = static_cast<DWORD>(wParam);
    const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    const bool win = (GetAsyncKeyState(VK_LWIN) & 0x8000) != 0 || (GetAsyncKeyState(VK_RWIN) & 0x8000) != 0;
    if (ctrl || alt || win)
        return false;
    if (asciiMode_)
        return false;
    if (composing_)
    {
        return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') ||
            vk == VK_SPACE || vk == VK_RETURN || vk == VK_BACK || vk == VK_ESCAPE ||
            vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT ||
            vk == VK_TAB || vk == VK_PRIOR || vk == VK_NEXT ||
            vk == VK_OEM_MINUS || vk == VK_OEM_PLUS || vk == VK_OEM_COMMA || vk == VK_OEM_PERIOD;
    }
    return vk >= 'A' && vk <= 'Z';
}

STDMETHODIMP TextService::OnSetFocus(BOOL) { return S_OK; }

STDMETHODIMP TextService::OnTestKeyDown(ITfContext*, WPARAM wParam, LPARAM, BOOL* eaten)
{
    if (!eaten) return E_POINTER;
    *eaten = ShouldEat(wParam) ? TRUE : FALSE;
    return S_OK;
}

STDMETHODIMP TextService::OnKeyDown(ITfContext* context, WPARAM wParam, LPARAM, BOOL* eaten)
{
    if (!eaten) return E_POINTER;
    if (!ShouldEat(wParam) && wParam != VK_SHIFT && wParam != VK_LSHIFT && wParam != VK_RSHIFT)
    {
        *eaten = FALSE;
        return S_OK;
    }

    KeyRequest req{};
    InitHeader(req.header, Command::KeyEvent, sizeof(req), GetTickCount64());
    req.structSize = sizeof(req) - sizeof(MessageHeader);
    req.virtualKey = static_cast<std::uint32_t>(wParam);
    req.flags = RequestFlagKeyDown | RequestFlagAnchorValid;
    req.anchor = QueryCaret(context);
    req.sessionId = GetCurrentThreadId();
    KeyResponse resp{};
    if (!SendRequest(req, resp))
    {
        *eaten = FALSE;
        return S_OK;
    }

    if ((resp.flags & ResponseFlagTextValid) && resp.text[0] != L'\0')
        Commit(context, resp.text);
    composing_ = (resp.flags & ResponseFlagComposing) != 0;
    asciiMode_ = (resp.flags & ResponseFlagAsciiMode) != 0;
    *eaten = (resp.flags & ResponseFlagHandled) ? TRUE : FALSE;
    return S_OK;
}

STDMETHODIMP TextService::OnTestKeyUp(ITfContext*, WPARAM wParam, LPARAM, BOOL* eaten)
{
    if (!eaten) return E_POINTER;
    *eaten = (composing_ || wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT) ? TRUE : FALSE;
    if (wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT)
        *eaten = FALSE;
    return S_OK;
}

STDMETHODIMP TextService::OnKeyUp(ITfContext* context, WPARAM wParam, LPARAM, BOOL* eaten)
{
    if (!eaten) return E_POINTER;
    if (wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT)
    {
        KeyRequest req{};
        InitHeader(req.header, Command::KeyEvent, sizeof(req), GetTickCount64());
        req.structSize = sizeof(req) - sizeof(MessageHeader);
        req.virtualKey = VK_SHIFT;
        req.sessionId = GetCurrentThreadId();
        req.anchor = QueryCaret(context);
        KeyResponse resp{};
        if (SendRequest(req, resp))
        {
            asciiMode_ = (resp.flags & ResponseFlagAsciiMode) != 0;
            composing_ = (resp.flags & ResponseFlagComposing) != 0;
        }
        *eaten = FALSE;
        return S_OK;
    }
    *eaten = composing_ ? TRUE : FALSE;
    return S_OK;
}

STDMETHODIMP TextService::OnPreservedKey(ITfContext*, REFGUID, BOOL* eaten)
{
    if (eaten) *eaten = FALSE;
    return S_OK;
}

STDMETHODIMP TextService::OnInitDocumentMgr(ITfDocumentMgr*) { return S_OK; }
STDMETHODIMP TextService::OnUninitDocumentMgr(ITfDocumentMgr*) { return S_OK; }
STDMETHODIMP TextService::OnSetFocus(ITfDocumentMgr* focus, ITfDocumentMgr*)
{
    KeyRequest req{};
    InitHeader(req.header, Command::FocusChanged, sizeof(req), GetTickCount64());
    req.structSize = sizeof(req) - sizeof(MessageHeader);
    req.sessionId = GetCurrentThreadId();
    req.flags = focus ? RequestFlagFocused : RequestFlagNone;
    KeyResponse resp{};
    SendRequest(req, resp);
    if (!focus) composing_ = false;
    return S_OK;
}
STDMETHODIMP TextService::OnPushContext(ITfContext*) { return S_OK; }
STDMETHODIMP TextService::OnPopContext(ITfContext*) { return S_OK; }
STDMETHODIMP TextService::OnCompositionTerminated(TfEditCookie, ITfComposition*)
{
    composing_ = false;
    return S_OK;
}
