#include "text_service.h"
#include "ipc_client.h"
#include "Protocol.h"

#include <oleauto.h>
#include <vector>

using namespace WeaselFluent;

namespace
{
void TipLog(const wchar_t* text)
{
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    std::wstring path = std::wstring(temp) + L"WeaselFluentTip.log";
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    DWORD written = 0;
    WriteFile(file, text, static_cast<DWORD>(wcslen(text) * sizeof(wchar_t)), &written, nullptr);
    const wchar_t nl[] = L"\r\n";
    WriteFile(file, nl, sizeof(nl) - sizeof(wchar_t), &written, nullptr);
    CloseHandle(file);
}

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
    else if (riid == IID_ITfFunctionProvider)
        *ppv = static_cast<ITfFunctionProvider*>(this);
    else if (riid == IID_ITfFunction || riid == IID_ITfFnGetPreferredTouchKeyboardLayout)
        *ppv = static_cast<ITfFnGetPreferredTouchKeyboardLayout*>(this);
    else if (riid == IID_ITfUIElement || riid == IID_ITfCandidateListUIElement)
        *ppv = static_cast<ITfCandidateListUIElement*>(this);
    else if (riid == IID_ITfCandidateListUIElementBehavior)
        *ppv = static_cast<ITfCandidateListUIElementBehavior*>(this);
    else if (riid == IID_ITfIntegratableCandidateListUIElement)
        *ppv = static_cast<ITfIntegratableCandidateListUIElement*>(this);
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
    const bool sinks = InitSinks();
    wchar_t line[128]{};
    swprintf_s(line, L"Activate client=%lu sinks=%d", clientId_, sinks ? 1 : 0);
    TipLog(line);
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
    if (composition_)
    {
        composition_->Release();
        composition_ = nullptr;
    }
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
    HRESULT keyHr = E_FAIL;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&keys))) && keys)
    {
        keyHr = keys->AdviseKeyEventSink(clientId_, static_cast<ITfKeyEventSink*>(this), TRUE);
        keys->Release();
    }
    ITfSourceSingle* single = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSourceSingle, reinterpret_cast<void**>(&single))) && single)
    {
        const HRESULT providerHr = single->AdviseSingleSink(clientId_, IID_ITfFunctionProvider, static_cast<ITfFunctionProvider*>(this));
        functionProviderAdvised_ = SUCCEEDED(providerHr);
        single->Release();
        wchar_t providerLine[96]{};
        swprintf_s(providerLine, L"AdviseFunctionProvider hr=0x%08X", static_cast<unsigned>(providerHr));
        TipLog(providerLine);
    }
    wchar_t line[128]{};
    swprintf_s(line, L"AdviseKeyEventSink hr=0x%08X", static_cast<unsigned>(keyHr));
    TipLog(line);
    SetKeyboardOpen(TRUE);
    return SUCCEEDED(keyHr);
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
    if (functionProviderAdvised_)
    {
        ITfSourceSingle* single = nullptr;
        if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSourceSingle, reinterpret_cast<void**>(&single))) && single)
        {
            single->UnadviseSingleSink(clientId_, IID_ITfFunctionProvider);
            single->Release();
        }
        functionProviderAdvised_ = false;
    }
    ClearCandidates();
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

class SetCompositionSession final : public ITfEditSession
{
public:
    SetCompositionSession(TextService* service, ITfContext* context, std::wstring text, bool finish, std::wstring commit)
        : service_(service), context_(context), text_(std::move(text)), finish_(finish), commit_(std::move(commit))
    {
        context_->AddRef();
    }
    ~SetCompositionSession() { context_->Release(); }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_ITfEditSession)
            *ppv = static_cast<ITfEditSession*>(this);
        if (*ppv)
        {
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
        if (!text_.empty())
        {
            if (!service_->composition_)
            {
                ITfContextComposition* compositions = nullptr;
                ITfInsertAtSelection* insert = nullptr;
                if (SUCCEEDED(context_->QueryInterface(IID_ITfContextComposition, reinterpret_cast<void**>(&compositions))) &&
                    SUCCEEDED(context_->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void**>(&insert))))
                {
                    ITfRange* range = nullptr;
                    if (SUCCEEDED(insert->InsertTextAtSelection(cookie, TF_IAS_QUERYONLY, nullptr, 0, &range)) && range)
                    {
                        compositions->StartComposition(cookie, range, service_, &service_->composition_);
                        range->Release();
                    }
                }
                if (insert) insert->Release();
                if (compositions) compositions->Release();
            }
            if (service_->composition_)
            {
                ITfRange* range = nullptr;
                if (SUCCEEDED(service_->composition_->GetRange(&range)) && range)
                {
                    range->SetText(cookie, 0, text_.c_str(), static_cast<LONG>(text_.size()));
                    range->Release();
                }
            }
        }

        if (finish_ && service_->composition_)
        {
            ITfRange* range = nullptr;
            if (SUCCEEDED(service_->composition_->GetRange(&range)) && range)
            {
                range->SetText(cookie, 0, commit_.c_str(), static_cast<LONG>(commit_.size()));
                range->Release();
            }
            service_->composition_->EndComposition(cookie);
            service_->composition_->Release();
            service_->composition_ = nullptr;
        }
        else if (finish_ && !commit_.empty())
        {
            ITfInsertAtSelection* insert = nullptr;
            if (SUCCEEDED(context_->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void**>(&insert))) && insert)
            {
                ITfRange* range = nullptr;
                insert->InsertTextAtSelection(cookie, 0, commit_.c_str(), static_cast<LONG>(commit_.size()), &range);
                if (range) range->Release();
                insert->Release();
            }
        }
        return S_OK;
    }

private:
    LONG ref_ = 1;
    TextService* service_ = nullptr;
    ITfContext* context_ = nullptr;
    std::wstring text_;
    bool finish_ = false;
    std::wstring commit_;
};

void TextService::UpdateComposition(ITfContext* context, const std::wstring& text, bool finish, const std::wstring& commit)
{
    if (!context) return;
    auto* session = new SetCompositionSession(this, context, text, finish, commit);
    HRESULT sessionHr = S_OK;
    context->RequestEditSession(clientId_, session, TF_ES_SYNC | TF_ES_READWRITE, &sessionHr);
    session->Release();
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
    *eaten = ShouldEat(TranslateKey(wParam)) ? TRUE : FALSE;
    return S_OK;
}

STDMETHODIMP TextService::OnKeyDown(ITfContext* context, WPARAM wParam, LPARAM, BOOL* eaten)
{
    if (!eaten) return E_POINTER;
    const UINT key = TranslateKey(wParam);
    if (!ShouldEat(key) && key != VK_SHIFT && key != VK_LSHIFT && key != VK_RSHIFT)
    {
        *eaten = FALSE;
        return S_OK;
    }

    KeyRequest req{};
    InitHeader(req.header, Command::KeyEvent, sizeof(req), GetTickCount64());
    req.structSize = sizeof(req) - sizeof(MessageHeader);
    req.virtualKey = key;
    req.flags = RequestFlagKeyDown | RequestFlagAnchorValid;
    req.anchor = QueryCaret(context);
    req.sessionId = GetCurrentThreadId();
    KeyResponse resp{};
    if (!SendRequest(req, resp))
    {
        *eaten = FALSE;
        return S_OK;
    }

    const bool commit = (resp.flags & ResponseFlagTextValid) && resp.text[0] != L'\0';
    if (commit)
        UpdateComposition(context, L"", true, resp.text);
    else if (resp.flags & ResponseFlagComposing)
        UpdateComposition(context, resp.preedit[0] ? resp.preedit : resp.text, false, L"");
    else if (composing_ || composition_)
        UpdateComposition(context, L"", true, L"");
    composing_ = (resp.flags & ResponseFlagComposing) != 0;
    asciiMode_ = (resp.flags & ResponseFlagAsciiMode) != 0;
    if (composing_)
        PublishCandidates(context, resp.candidates, resp.highlightedIndex);
    else
        ClearCandidates();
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
    ClearCandidates();
    return S_OK;
}

UINT TextService::TranslateKey(WPARAM wParam) const
{
    if (wParam != VK_PACKET)
        return static_cast<UINT>(wParam);
    BYTE state[256]{};
    WCHAR ch = 0;
    if (!GetKeyboardState(state) || ToUnicode(VK_PACKET, 0, state, &ch, 1, 0) != 1)
        return VK_PACKET;
    if (ch == 0xF003)
        return VK_NEXT;
    if (ch == 0xF004)
        return VK_PRIOR;
    if (ch >= L'a' && ch <= L'z')
        return static_cast<UINT>(ch - L'a' + L'A');
    if (ch >= L'A' && ch <= L'Z')
        return ch;
    if (ch >= L'0' && ch <= L'9')
        return ch;
    if (ch == L' ')
        return VK_SPACE;
    if (ch == L'\b')
        return VK_BACK;
    if (ch == L'\r')
        return VK_RETURN;
    return VK_PACKET;
}

STDMETHODIMP TextService::GetType(GUID* guid)
{
    if (!guid) return E_POINTER;
    *guid = WeaselFluent::kTipClsid;
    return S_OK;
}

STDMETHODIMP TextService::GetDescription(BSTR* desc)
{
    if (!desc) return E_POINTER;
    *desc = SysAllocString(L"小狼毫 WinUI");
    return *desc ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP TextService::GetFunction(REFGUID guid, REFIID riid, IUnknown** punk)
{
    if (!punk) return E_POINTER;
    *punk = nullptr;
    if (guid != GUID_NULL && guid != IID_ITfFnGetPreferredTouchKeyboardLayout)
        return E_NOINTERFACE;
    return QueryInterface(riid, reinterpret_cast<void**>(punk));
}

STDMETHODIMP TextService::GetDisplayName(BSTR* name)
{
    return GetDescription(name);
}

STDMETHODIMP TextService::GetLayout(TKBLayoutType* type, WORD* layoutId)
{
    if (!type || !layoutId) return E_INVALIDARG;
    *type = TKBLT_OPTIMIZED;
    *layoutId = 0x0804; // TKBL_OPT_SIMPLIFIED_CHINESE_PINYIN
    TipLog(L"GetLayout optimized zh-Hans");
    return S_OK;
}

void TextService::SetKeyboardOpen(BOOL open)
{
    if (!threadMgr_) return;
    ITfCompartmentMgr* mgr = nullptr;
    if (FAILED(threadMgr_->QueryInterface(IID_ITfCompartmentMgr, reinterpret_cast<void**>(&mgr))) || !mgr)
        return;
    ITfCompartment* compartment = nullptr;
    if (SUCCEEDED(mgr->GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, &compartment)) && compartment)
    {
        VARIANT value;
        VariantInit(&value);
        value.vt = VT_I4;
        value.lVal = open ? 1 : 0;
        compartment->SetValue(clientId_, &value);
        compartment->Release();
    }
    mgr->Release();
}

STDMETHODIMP TextService::GetGUID(GUID* guid)
{
    if (!guid) return E_POINTER;
    *guid = WeaselFluent::kProfileGuid;
    return S_OK;
}

STDMETHODIMP TextService::Show(BOOL show)
{
    uiShown_ = show == TRUE;
    return S_OK;
}

STDMETHODIMP TextService::IsShown(BOOL* show)
{
    if (!show) return E_POINTER;
    *show = uiShown_ ? TRUE : FALSE;
    return S_OK;
}

STDMETHODIMP TextService::GetUpdatedFlags(DWORD* flags)
{
    if (!flags) return E_POINTER;
    *flags = updatedFlags_;
    return S_OK;
}

STDMETHODIMP TextService::GetDocumentMgr(ITfDocumentMgr** doc)
{
    if (!doc) return E_POINTER;
    *doc = nullptr;
    if (!threadMgr_) return E_FAIL;
    return threadMgr_->GetFocus(doc);
}

STDMETHODIMP TextService::GetCount(UINT* count)
{
    if (!count) return E_POINTER;
    *count = static_cast<UINT>(candidates_.size());
    return S_OK;
}

STDMETHODIMP TextService::GetSelection(UINT* index)
{
    if (!index) return E_POINTER;
    *index = selection_;
    return S_OK;
}

STDMETHODIMP TextService::GetString(UINT index, BSTR* text)
{
    if (!text) return E_POINTER;
    *text = nullptr;
    if (index >= candidates_.size()) return E_INVALIDARG;
    *text = SysAllocString(candidates_[index].c_str());
    return *text ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP TextService::GetPageIndex(UINT* index, UINT size, UINT* pageCount)
{
    if (!pageCount) return E_POINTER;
    *pageCount = candidates_.empty() ? 0 : 1;
    if (index && size > 0)
        index[0] = 0;
    return S_OK;
}

STDMETHODIMP TextService::SetPageIndex(UINT*, UINT) { return S_OK; }

STDMETHODIMP TextService::GetCurrentPage(UINT* page)
{
    if (!page) return E_POINTER;
    *page = 0;
    return S_OK;
}

void TextService::PublishCandidates(ITfContext* context, const wchar_t* packed, UINT selection)
{
    candidates_.clear();
    if (packed)
    {
        std::wstring all = packed;
        size_t start = 0;
        while (start <= all.size())
        {
            const size_t end = all.find(L'\n', start);
            const std::wstring item = all.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
            if (!item.empty())
                candidates_.push_back(item);
            if (end == std::wstring::npos)
                break;
            start = end + 1;
        }
    }
    selection_ = selection;
    updatedFlags_ = TF_CLUIE_STRING | TF_CLUIE_SELECTION | TF_CLUIE_COUNT | TF_CLUIE_CURRENTPAGE;
    if (!threadMgr_) return;
    ITfUIElementMgr* ui = nullptr;
    if (FAILED(threadMgr_->QueryInterface(IID_ITfUIElementMgr, reinterpret_cast<void**>(&ui))) || !ui)
        return;
    if (uiElementId_ == TF_INVALID_COOKIE)
    {
        BOOL show = TRUE;
        if (SUCCEEDED(ui->BeginUIElement(static_cast<ITfCandidateListUIElement*>(this), &show, &uiElementId_)))
        {
            uiShown_ = show == TRUE;
            NotifyIntegratedUi(!uiShown_);
            TipLog(uiShown_ ? L"BeginUIElement show" : L"BeginUIElement integrated");
        }
    }
    else
    {
        ui->UpdateUIElement(uiElementId_);
    }
    ui->Release();
    (void)context;
}

void TextService::ClearCandidates()
{
    candidates_.clear();
    if (threadMgr_ && uiElementId_ != TF_INVALID_COOKIE)
    {
        ITfUIElementMgr* ui = nullptr;
        if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfUIElementMgr, reinterpret_cast<void**>(&ui))) && ui)
        {
            ui->EndUIElement(uiElementId_);
            ui->Release();
        }
        uiElementId_ = TF_INVALID_COOKIE;
    }
    NotifyIntegratedUi(false);
}

void TextService::NotifyIntegratedUi(bool integrated)
{
    KeyRequest req{};
    InitHeader(req.header, Command::SetUiIntegrated, sizeof(req), GetTickCount64());
    req.structSize = sizeof(req) - sizeof(MessageHeader);
    req.sessionId = GetCurrentThreadId();
    req.flags = integrated ? RequestFlagIntegratedUi : RequestFlagNone;
    KeyResponse resp{};
    SendRequest(req, resp);
}

ITfContext* TextService::TopContext()
{
    if (!threadMgr_)
        return nullptr;
    ITfDocumentMgr* doc = nullptr;
    if (FAILED(threadMgr_->GetFocus(&doc)) || !doc)
        return nullptr;
    ITfContext* context = nullptr;
    doc->GetTop(&context);
    doc->Release();
    return context;
}

STDMETHODIMP TextService::SetSelection(UINT index)
{
    if (index >= candidates_.size())
        return E_INVALIDARG;
    selection_ = index;
    KeyRequest req{};
    InitHeader(req.header, Command::SelectCandidate, sizeof(req), GetTickCount64());
    req.structSize = sizeof(req) - sizeof(MessageHeader);
    req.sessionId = GetCurrentThreadId();
    req.candidateIndex = index;
    req.flags = RequestFlagPreview;
    KeyResponse resp{};
    SendRequest(req, resp);
    updatedFlags_ = TF_CLUIE_SELECTION;
    return S_OK;
}

STDMETHODIMP TextService::Finalize()
{
    if (selection_ >= candidates_.size())
        return E_FAIL;
    KeyRequest req{};
    InitHeader(req.header, Command::SelectCandidate, sizeof(req), GetTickCount64());
    req.structSize = sizeof(req) - sizeof(MessageHeader);
    req.sessionId = GetCurrentThreadId();
    req.candidateIndex = selection_;
    KeyResponse resp{};
    if (!SendRequest(req, resp))
        return E_FAIL;
    ITfContext* context = TopContext();
    if (context)
    {
        if ((resp.flags & ResponseFlagTextValid) && resp.text[0])
            UpdateComposition(context, L"", true, resp.text);
        context->Release();
    }
    composing_ = false;
    ClearCandidates();
    return S_OK;
}

STDMETHODIMP TextService::Abort()
{
    ITfContext* context = TopContext();
    if (context)
    {
        UpdateComposition(context, L"", true, L"");
        context->Release();
    }
    composing_ = false;
    ClearCandidates();
    return S_OK;
}

STDMETHODIMP TextService::SetIntegrationStyle(GUID)
{
    return S_OK;
}

STDMETHODIMP TextService::GetSelectionStyle(TfIntegratableCandidateListSelectionStyle* style)
{
    if (!style)
        return E_POINTER;
    *style = STYLE_ACTIVE_SELECTION;
    return S_OK;
}

STDMETHODIMP TextService::OnKeyDown(WPARAM wParam, LPARAM lParam, BOOL* eaten)
{
    ITfContext* context = TopContext();
    const HRESULT hr = TextService::OnKeyDown(context, wParam, lParam, eaten);
    if (context)
        context->Release();
    return hr;
}

STDMETHODIMP TextService::ShowCandidateNumbers(BOOL* show)
{
    if (!show)
        return E_POINTER;
    *show = TRUE;
    return S_OK;
}

STDMETHODIMP TextService::FinalizeExactCompositionString()
{
    return Finalize();
}
