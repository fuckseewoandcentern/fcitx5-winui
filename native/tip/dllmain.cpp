#include "text_service.h"
#include "ime_server.h"
#include "Protocol.h"

HINSTANCE g_instance = nullptr;
LONG g_dllRef = 0;

void DllAddRef() { InterlockedIncrement(&g_dllRef); }
void DllRelease() { InterlockedDecrement(&g_dllRef); }

class ClassFactory final : public IClassFactory
{
public:
    ClassFactory() { DllAddRef(); }
    ~ClassFactory() { DllRelease(); }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IClassFactory)
        {
            *ppv = static_cast<IClassFactory*>(this);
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
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        auto* service = new TextService();
        const HRESULT hr = service->QueryInterface(riid, ppv);
        service->Release();
        wchar_t line[96]{};
        swprintf_s(line, L"CreateInstance hr=0x%08X", static_cast<unsigned>(hr));
        OutputDebugStringW(line);
        return hr;
    }
    STDMETHODIMP LockServer(BOOL lock) override
    {
        if (lock) DllAddRef();
        else DllRelease();
        return S_OK;
    }

private:
    LONG ref_ = 1;
};

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_instance = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void** ppv)
{
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (clsid != WeaselFluent::kTipClsid)
        return CLASS_E_CLASSNOTAVAILABLE;
    auto* factory = new ClassFactory();
    const HRESULT hr = factory->QueryInterface(riid, ppv);
    factory->Release();
    return hr;
}

STDAPI DllCanUnloadNow()
{
    return g_dllRef <= 0 ? S_OK : S_FALSE;
}

STDAPI DllRegisterServer();
STDAPI DllUnregisterServer();

namespace
{
IClassFactory* g_localFactory = nullptr;
DWORD g_localCookie = 0;
}

STDAPI StartWeaselLocalServer()
{
    if (g_localCookie != 0)
        return S_FALSE;

    auto* factory = CreateImeServerFactory();
    const HRESULT hr = CoRegisterClassObject(
        WeaselFluent::kTipClsid,
        factory,
        CLSCTX_LOCAL_SERVER,
        REGCLS_MULTIPLEUSE | REGCLS_SUSPENDED,
        &g_localCookie);
    if (FAILED(hr))
    {
        factory->Release();
        g_localCookie = 0;
        return hr;
    }
    g_localFactory = factory;
    const HRESULT resumed = CoResumeClassObjects();
    wchar_t line[96]{};
    swprintf_s(line, L"StartWeaselLocalServer hr=0x%08X", static_cast<unsigned>(resumed));
    OutputDebugStringW(line);
    return resumed;
}

STDAPI StopWeaselLocalServer()
{
    if (g_localCookie != 0)
    {
        CoRevokeClassObject(g_localCookie);
        g_localCookie = 0;
    }
    if (g_localFactory)
    {
        g_localFactory->Release();
        g_localFactory = nullptr;
    }
    return S_OK;
}
