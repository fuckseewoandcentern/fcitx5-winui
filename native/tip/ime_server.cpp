#include "ime_server.h"
#include "Protocol.h"
#include "text_service.h"

#include <atomic>
#include <string>

namespace
{
void ServerLog(const wchar_t* text)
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

class ImeServer final : public IImeServer
{
public:
    ImeServer()
    {
        DllAddRef();
        CoAddRefServerProcess();
        ServerLog(L"IImeServer created");
    }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IImeServer)
            *ppv = static_cast<IImeServer*>(this);
        if (*ppv)
        {
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override { return refs_.fetch_add(1) + 1; }

    STDMETHODIMP_(ULONG) Release() override
    {
        const ULONG n = refs_.fetch_sub(1) - 1;
        if (n == 0) delete this;
        return n;
    }

    STDMETHODIMP EnableProfile(LANGID langid, REFGUID profileGuid) override
    {
        const bool ok = langid == WeaselFluent::kLangId && IsEqualGUID(profileGuid, WeaselFluent::kProfileGuid);
        ServerLog(ok ? L"IImeServer EnableProfile" : L"IImeServer EnableProfile rejected");
        return ok ? S_OK : E_INVALIDARG;
    }

    STDMETHODIMP DisableProfile(LANGID, REFGUID) override
    {
        ServerLog(L"IImeServer DisableProfile");
        return S_OK;
    }

private:
    ~ImeServer()
    {
        CoReleaseServerProcess();
        DllRelease();
    }

    std::atomic<ULONG> refs_{ 1 };
};

class ImeServerFactory final : public IClassFactory
{
public:
    ImeServerFactory() { DllAddRef(); }
    ~ImeServerFactory() { DllRelease(); }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IClassFactory)
            *ppv = static_cast<IClassFactory*>(this);
        if (*ppv)
        {
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&refs_); }
    STDMETHODIMP_(ULONG) Release() override
    {
        const ULONG n = InterlockedDecrement(&refs_);
        if (n == 0) delete this;
        return n;
    }

    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        if (riid != IID_IUnknown && riid != IID_IImeServer)
            return E_NOINTERFACE;
        auto* server = new ImeServer();
        const HRESULT hr = server->QueryInterface(riid, ppv);
        server->Release();
        return hr;
    }

    STDMETHODIMP LockServer(BOOL lock) override
    {
        if (lock) DllAddRef();
        else DllRelease();
        return S_OK;
    }

private:
    LONG refs_ = 1;
};
}

IClassFactory* CreateImeServerFactory()
{
    return new ImeServerFactory();
}
