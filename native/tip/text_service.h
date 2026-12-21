#pragma once

#include <ctffunc.h>
#include <msctf.h>
#include <string>
#include <vector>

class TextService final :
    public ITfTextInputProcessorEx,
    public ITfKeyEventSink,
    public ITfThreadMgrEventSink,
    public ITfCompositionSink,
    public ITfFunctionProvider,
    public ITfFnGetPreferredTouchKeyboardLayout,
    public ITfCandidateListUIElementBehavior,
    public ITfIntegratableCandidateListUIElement
{
public:
    TextService();
    ~TextService();

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    STDMETHODIMP Activate(ITfThreadMgr* threadMgr, TfClientId clientId) override;
    STDMETHODIMP Deactivate() override;
    STDMETHODIMP ActivateEx(ITfThreadMgr* threadMgr, TfClientId clientId, DWORD flags) override;

    STDMETHODIMP OnSetFocus(BOOL foreground) override;
    STDMETHODIMP OnTestKeyDown(ITfContext* context, WPARAM wParam, LPARAM lParam, BOOL* eaten) override;
    STDMETHODIMP OnKeyDown(ITfContext* context, WPARAM wParam, LPARAM lParam, BOOL* eaten) override;
    STDMETHODIMP OnTestKeyUp(ITfContext* context, WPARAM wParam, LPARAM lParam, BOOL* eaten) override;
    STDMETHODIMP OnKeyUp(ITfContext* context, WPARAM wParam, LPARAM lParam, BOOL* eaten) override;
    STDMETHODIMP OnPreservedKey(ITfContext* context, REFGUID guid, BOOL* eaten) override;

    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr* doc) override;
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr* doc) override;
    STDMETHODIMP OnSetFocus(ITfDocumentMgr* focus, ITfDocumentMgr* prev) override;
    STDMETHODIMP OnPushContext(ITfContext* context) override;
    STDMETHODIMP OnPopContext(ITfContext* context) override;

    STDMETHODIMP OnCompositionTerminated(TfEditCookie cookie, ITfComposition* composition) override;

    STDMETHODIMP GetType(GUID* guid) override;
    STDMETHODIMP GetDescription(BSTR* desc) override;
    STDMETHODIMP GetFunction(REFGUID guid, REFIID riid, IUnknown** punk) override;
    STDMETHODIMP GetDisplayName(BSTR* name) override;
    STDMETHODIMP GetLayout(TKBLayoutType* type, WORD* layoutId) override;

    STDMETHODIMP GetGUID(GUID* guid) override;
    STDMETHODIMP Show(BOOL show) override;
    STDMETHODIMP IsShown(BOOL* show) override;
    STDMETHODIMP GetUpdatedFlags(DWORD* flags) override;
    STDMETHODIMP GetDocumentMgr(ITfDocumentMgr** doc) override;
    STDMETHODIMP GetCount(UINT* count) override;
    STDMETHODIMP GetSelection(UINT* index) override;
    STDMETHODIMP GetString(UINT index, BSTR* text) override;
    STDMETHODIMP GetPageIndex(UINT* index, UINT size, UINT* pageCount) override;
    STDMETHODIMP SetPageIndex(UINT* index, UINT pageCount) override;
    STDMETHODIMP GetCurrentPage(UINT* page) override;
    STDMETHODIMP SetSelection(UINT index) override;
    STDMETHODIMP Finalize() override;
    STDMETHODIMP Abort() override;

    STDMETHODIMP SetIntegrationStyle(GUID guidIntegrationStyle) override;
    STDMETHODIMP GetSelectionStyle(TfIntegratableCandidateListSelectionStyle* style) override;
    STDMETHODIMP OnKeyDown(WPARAM wParam, LPARAM lParam, BOOL* eaten) override;
    STDMETHODIMP ShowCandidateNumbers(BOOL* show) override;
    STDMETHODIMP FinalizeExactCompositionString() override;

private:
    bool InitSinks();
    void UninitSinks();
    RECT QueryCaret(ITfContext* context);
    void Commit(ITfContext* context, const std::wstring& text);
    void UpdateComposition(ITfContext* context, const std::wstring& text, bool finish, const std::wstring& commit);
    friend class SetCompositionSession;
    bool ShouldEat(WPARAM wParam) const;

    LONG refCount_ = 1;
    ITfThreadMgr* threadMgr_ = nullptr;
    TfClientId clientId_ = TF_CLIENTID_NULL;
    DWORD threadMgrCookie_ = TF_INVALID_COOKIE;
    bool composing_ = false;
    bool asciiMode_ = false;
    ITfComposition* composition_ = nullptr;
    bool uiShown_ = true;
    bool functionProviderAdvised_ = false;
    DWORD uiElementId_ = TF_INVALID_COOKIE;
    DWORD updatedFlags_ = 0;
    UINT selection_ = 0;
    std::vector<std::wstring> candidates_;
    void PublishCandidates(ITfContext* context, const wchar_t* packed, UINT selection);
    void ClearCandidates();
    UINT TranslateKey(WPARAM wParam) const;
    void SetKeyboardOpen(BOOL open);
    void NotifyIntegratedUi(bool integrated);
    ITfContext* TopContext();
};

extern HINSTANCE g_instance;
extern LONG g_dllRef;
void DllAddRef();
void DllRelease();
