#include "Protocol.h"

#include <msctf.h>
#include <string>

extern HINSTANCE g_instance;

using namespace WeaselFluent;

namespace
{
std::wstring GuidText(REFGUID guid)
{
    wchar_t text[39]{};
    StringFromGUID2(guid, text, 39);
    return text;
}

bool SetSz(HKEY root, const std::wstring& sub, const wchar_t* name, const std::wstring& value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, sub.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    const LONG rc = RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}

HRESULT RegisterCom(const std::wstring& dllPath)
{
    const std::wstring clsid = L"Software\\Classes\\CLSID\\" + GuidText(kTipClsid);
    if (!SetSz(HKEY_CURRENT_USER, clsid, nullptr, L"WeaselFluent WinUI TIP") ||
        !SetSz(HKEY_CURRENT_USER, clsid + L"\\InprocServer32", nullptr, dllPath) ||
        !SetSz(HKEY_CURRENT_USER, clsid + L"\\InprocServer32", L"ThreadingModel", L"Apartment"))
    {
        return E_FAIL;
    }
    SetSz(HKEY_LOCAL_MACHINE, clsid, nullptr, L"WeaselFluent WinUI TIP");
    SetSz(HKEY_LOCAL_MACHINE, clsid + L"\\InprocServer32", nullptr, dllPath);
    SetSz(HKEY_LOCAL_MACHINE, clsid + L"\\InprocServer32", L"ThreadingModel", L"Apartment");
    return S_OK;
}

HRESULT RegisterProfile(const std::wstring& dllPath)
{
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
    if (FAILED(hr) || !profiles)
        return hr;

    hr = profiles->Register(kTipClsid);
    if (SUCCEEDED(hr))
    {
        hr = profiles->AddLanguageProfile(
            kTipClsid, kLangId, kProfileGuid,
            L"小狼毫 WinUI", 8,
            dllPath.c_str(), static_cast<ULONG>(dllPath.size()), 0);
    }
    if (SUCCEEDED(hr))
        hr = profiles->EnableLanguageProfile(kTipClsid, kLangId, kProfileGuid, TRUE);
    // DualMode + TSF3 + LocalServer are registered for both Windows 10 and Windows 11.
    profiles->Release();
    if (FAILED(hr))
        return hr;

    ITfCategoryMgr* cats = nullptr;
    hr = CoCreateInstance(
        CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfCategoryMgr, reinterpret_cast<void**>(&cats));
    if (FAILED(hr) || !cats)
        return hr;

    const GUID categories[] = {
        { 0x34745C63, 0xB2F0, 0x4784, { 0x8B, 0x67, 0x5E, 0x12, 0xC8, 0x70, 0x1A, 0x31 } },
        { 0x13A016DF, 0x560B, 0x46CD, { 0x94, 0x7A, 0x4C, 0x3A, 0xF1, 0xE0, 0xE3, 0x5D } },
        { 0x25504FB4, 0x7BAB, 0x4BC1, { 0x9C, 0x69, 0xCF, 0x81, 0x89, 0x0F, 0x0E, 0xF5 } },
        { 0x49D2F9CF, 0x1F5E, 0x11D7, { 0xA6, 0xD3, 0x00, 0x06, 0x5B, 0x84, 0x43, 0x5C } },
        { 0x364215D9, 0x75BC, 0x11D7, { 0xA6, 0xEF, 0x00, 0x06, 0x5B, 0x84, 0x43, 0x5C } },
        { 0x046B8C80, 0x1647, 0x40F7, { 0x9B, 0x21, 0xB9, 0x3B, 0x81, 0xAA, 0xBC, 0x1B } },
        { 0x74769EE9, 0x4A66, 0x4F9D, { 0x90, 0xD6, 0xBF, 0x8B, 0x7C, 0x3E, 0xB4, 0x61 } },
        { 0x07DCB4AF, 0x98DE, 0x4548, { 0xBE, 0xF7, 0x25, 0xBD, 0x45, 0x97, 0x9A, 0x1F } },
        { 0x3AF314A2, 0xD79F, 0x4B1B, { 0x99, 0x92, 0x15, 0x08, 0x6D, 0x33, 0x9B, 0x05 } },
        { 0x49D2F9CE, 0x1F5E, 0x11D7, { 0xA6, 0xD3, 0x00, 0x06, 0x5B, 0x84, 0x43, 0x5C } },
        { 0xCCF05DD7, 0x4A87, 0x11D7, { 0xA6, 0xE2, 0x00, 0x06, 0x5B, 0x84, 0x43, 0x5C } },
    };
    for (const GUID& cat : categories)
    {
        const HRESULT catHr = cats->RegisterCategory(kTipClsid, cat, kTipClsid);
        if (FAILED(catHr) && SUCCEEDED(hr))
            hr = catHr;
    }
    cats->Release();
    return hr;
}
}

STDAPI DllRegisterServer()
{
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(g_instance, path, MAX_PATH))
        return E_FAIL;
    const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HRESULT hr = RegisterCom(path);
    if (SUCCEEDED(hr))
        hr = RegisterProfile(path);
    if (SUCCEEDED(co))
        CoUninitialize();
    return hr;
}

STDAPI DllUnregisterServer()
{
    const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ITfInputProcessorProfiles* profiles = nullptr;
    if (SUCCEEDED(CoCreateInstance(
            CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
            IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles))) &&
        profiles)
    {
        profiles->EnableLanguageProfile(kTipClsid, kLangId, kProfileGuid, FALSE);
        profiles->Unregister(kTipClsid);
        profiles->Release();
    }
    const std::wstring clsid = L"Software\\Classes\\CLSID\\" + GuidText(kTipClsid);
    RegDeleteTreeW(HKEY_CURRENT_USER, clsid.c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, clsid.c_str());
    if (SUCCEEDED(co))
        CoUninitialize();
    return S_OK;
}
