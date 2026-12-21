#include "Protocol.h"

#include <MinHook.h>
#include <ctffunc.h>
#include <msctf.h>
#include <roapi.h>
#include <winstring.h>

#include <atomic>
#include <string>

#pragma comment(lib, "runtimeobject.lib")

namespace
{
// Microsoft Pinyin TSF3 profile. LayoutData maps this tip to
// chinese-simp-mstsf3pinyin, whose stacks include 12-key, one/two-handed,
// and simplified Chinese handwriting.
constexpr wchar_t kTsf3PinyinTip[] =
    L"0804:{5ec942f1-4fcf-4ca5-898c-f060e0065c6d}{6fd44d29-32d2-4478-8788-1551c35fa8dd}";
constexpr wchar_t kStoreClass[] =
    L"WindowsInternal.ComposableShell.Experiences.TextInputUndocked.LayoutData.KeyboardDataStore";
constexpr wchar_t kKeyboardSet[] = L"KeyboardSet.Common";
const GUID kIidKeyboardDataStore =
{ 0xE869001E, 0xF9E2, 0x314F, { 0x93, 0x7C, 0xA0, 0xBE, 0x4A, 0x48, 0x45, 0x2F } };

using GetByTipFn = HRESULT(STDMETHODCALLTYPE*)(void* self, HSTRING tip, void** keyboard);
using GetKeyboardSetFn = HRESULT(STDMETHODCALLTYPE*)(void* self, HSTRING name, void** set);
using ActivateFn = HRESULT(STDMETHODCALLTYPE*)(void* self, IInspectable** instance);
using GetFactoryFn = HRESULT(WINAPI*)(HSTRING classId, IInspectable** factory);

GetByTipFn g_origGetByTip = nullptr;
using TipLayoutFn = UINT_PTR(__fastcall*)(void* self, void* context, DWORD type, WORD layoutId, WORD extra);
TipLayoutFn g_origTipLayout = nullptr;
std::atomic_bool g_hooked{ false };
std::atomic_bool g_tipHooked{ false };

template<typename Fn>
Fn Slot(void* object, int index)
{
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(object))[index]);
}

void Log(const wchar_t* text)
{
    OutputDebugStringW(text);
    OutputDebugStringW(L"\n");
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    std::wstring path = std::wstring(temp) + L"WeaselFluentTip3.log";
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    DWORD written = 0;
    WriteFile(file, text, static_cast<DWORD>(wcslen(text) * sizeof(wchar_t)), &written, nullptr);
    const wchar_t nl[] = L"\r\n";
    WriteFile(file, nl, sizeof(nl) - sizeof(wchar_t), &written, nullptr);
    CloseHandle(file);
}

bool ContainsOurClsid(const wchar_t* tip)
{
    if (!tip)
        return false;
    wchar_t clsid[39]{};
    StringFromGUID2(WeaselFluent::kTipClsid, clsid, 39);
    const size_t n = wcslen(clsid);
    for (const wchar_t* p = tip; *p; ++p)
    {
        if (_wcsnicmp(p, clsid, n) == 0)
            return true;
    }
    return false;
}

HRESULT STDMETHODCALLTYPE HookGetKeyboardByTipString(void* self, HSTRING tip, void** keyboard)
{
    const wchar_t* text = tip ? WindowsGetStringRawBuffer(tip, nullptr) : nullptr;
    if (!ContainsOurClsid(text) || !g_origGetByTip)
        return g_origGetByTip ? g_origGetByTip(self, tip, keyboard) : E_UNEXPECTED;

    HSTRING alias = nullptr;
    const HRESULT created = WindowsCreateString(kTsf3PinyinTip, static_cast<UINT32>(wcslen(kTsf3PinyinTip)), &alias);
    if (FAILED(created))
        return g_origGetByTip(self, tip, keyboard);

    Log(L"[WeaselTIP3] touch keyboard layout lookup aliased to Microsoft Pinyin TSF3");
    const HRESULT hr = g_origGetByTip(self, alias, keyboard);
    WindowsDeleteString(alias);
    return hr;
}

bool InstallHook()
{
    HMODULE layout = GetModuleHandleW(L"LayoutData.dll");
    if (!layout)
        return false;

    auto getFactory = reinterpret_cast<GetFactoryFn>(GetProcAddress(layout, "DllGetActivationFactory"));
    if (!getFactory)
        return false;

    const HRESULT ro = RoInitialize(RO_INIT_SINGLETHREADED);
    HSTRING className = nullptr;
    WindowsCreateString(kStoreClass, static_cast<UINT32>(wcslen(kStoreClass)), &className);
    IInspectable* factory = nullptr;
    HRESULT hr = getFactory(className, &factory);
    WindowsDeleteString(className);
    if (FAILED(hr) || !factory)
    {
        if (SUCCEEDED(ro))
            RoUninitialize();
        return false;
    }

    IInspectable* store = nullptr;
    hr = Slot<ActivateFn>(factory, 6)(factory, &store);
    factory->Release();
    if (FAILED(hr) || !store)
    {
        if (SUCCEEDED(ro))
            RoUninitialize();
        return false;
    }

    void* typed = nullptr;
    hr = store->QueryInterface(kIidKeyboardDataStore, &typed);
    store->Release();
    if (FAILED(hr) || !typed)
    {
        if (SUCCEEDED(ro))
            RoUninitialize();
        return false;
    }

    HSTRING setName = nullptr;
    WindowsCreateString(kKeyboardSet, static_cast<UINT32>(wcslen(kKeyboardSet)), &setName);
    void* set = nullptr;
    hr = Slot<GetKeyboardSetFn>(typed, 14)(typed, setName, &set);
    WindowsDeleteString(setName);
    Slot<ULONG(STDMETHODCALLTYPE*)(void*)>(typed, 2)(typed);
    if (FAILED(hr) || !set)
    {
        if (SUCCEEDED(ro))
            RoUninitialize();
        return false;
    }

    auto* target = static_cast<BYTE*>((*reinterpret_cast<void***>(set))[15]);
    Slot<ULONG(STDMETHODCALLTYPE*)(void*)>(set, 2)(set);
    // The vtable entry is an 8-byte this-adjust thunk. Hook the real body so
    // MinHook does not overwrite the next method.
    if (target && target[0] == 0x48 && target[1] == 0x83 && target[2] == 0xE9 && target[3] == 0x08 && target[4] == 0xE9)
    {
        const INT32 rel = *reinterpret_cast<INT32*>(target + 5);
        target = target + 9 + rel;
    }
    if (SUCCEEDED(ro))
        RoUninitialize();
    if (!target)
        return false;

    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED)
        return false;
    if (MH_CreateHook(target, reinterpret_cast<void*>(&HookGetKeyboardByTipString), reinterpret_cast<void**>(&g_origGetByTip)) != MH_OK)
        return false;
    if (MH_EnableHook(target) != MH_OK)
        return false;

    wchar_t line[96]{};
    swprintf_s(line, L"[WeaselTIP3] hooked GetKeyboardByTipString %p", target);
    Log(line);
    return true;
}

bool OurProfileActive()
{
    ITfInputProcessorProfileMgr* profiles = nullptr;
    if (FAILED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
            IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profiles))) || !profiles)
        return false;
    TF_INPUTPROCESSORPROFILE profile{};
    const HRESULT hr = profiles->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &profile);
    profiles->Release();
    return SUCCEEDED(hr) && IsEqualGUID(profile.clsid, WeaselFluent::kTipClsid);
}

UINT_PTR __fastcall HookTipLayout(void* self, void* context, DWORD type, WORD layoutId, WORD extra)
{
    if (OurProfileActive())
    {
        type = TKBLT_OPTIMIZED;
        layoutId = TKBL_OPT_SIMPLIFIED_CHINESE_PINYIN;
        Log(L"[WeaselTIP3] TabTip layout forced to optimized zh-Hans pinyin");
    }
    return g_origTipLayout ? g_origTipLayout(self, context, type, layoutId, extra) : 0;
}

bool InstallTipLayoutHook()
{
    HMODULE tiptsf = GetModuleHandleW(L"tiptsf.dll");
    if (!tiptsf)
        return false;
    // tiptsf applies the touch keyboard layout here. TSF3 activation never loads
    // our in-proc TIP, so the preferred-layout query is skipped and TabTip stays
    // on the generic keyboard. Force the Microsoft Pinyin layout instead.
    void* target = reinterpret_cast<BYTE*>(tiptsf) + 0x5BDA0;
    const BYTE* bytes = static_cast<const BYTE*>(target);
    // sub rsp, 0xc8
    if (!(bytes[0] == 0x48 && bytes[1] == 0x81 && bytes[2] == 0xEC && bytes[3] == 0xC8))
        return false;
    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED)
        return false;
    if (MH_CreateHook(target, reinterpret_cast<void*>(&HookTipLayout), reinterpret_cast<void**>(&g_origTipLayout)) != MH_OK)
        return false;
    if (MH_EnableHook(target) != MH_OK)
        return false;
    Log(L"[WeaselTIP3] hooked tiptsf touch keyboard layout query");
    return true;
}

DWORD WINAPI HookThread(LPVOID)
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    for (int i = 0; i < 80; ++i)
    {
        if (!g_hooked.load() && GetModuleHandleW(L"LayoutData.dll") && InstallHook())
            g_hooked.store(true);
        if (!g_tipHooked.load() && InstallTipLayoutHook())
            g_tipHooked.store(true);
        if (g_hooked.load() && g_tipHooked.load())
            return 0;
        if (g_tipHooked.load() && !GetModuleHandleW(L"LayoutData.dll") && i > 20)
            return 0;
        Sleep(150);
    }
    if (!g_hooked.load() && !g_tipHooked.load())
        Log(L"[WeaselTIP3] touch keyboard layout hook was not installed");
    return (g_hooked.load() || g_tipHooked.load()) ? 0 : 1;
}
}

extern "C" __declspec(dllexport) HRESULT WINAPI StartWeaselTouchKeyboardHook()
{
    if (g_hooked.load())
        return S_FALSE;
    HANDLE thread = CreateThread(nullptr, 0, HookThread, nullptr, 0, nullptr);
    if (!thread)
        return HRESULT_FROM_WIN32(GetLastError());
    CloseHandle(thread);
    return S_OK;
}
