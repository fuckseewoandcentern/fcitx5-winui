#include "core_text.h"
#include "Protocol.h"

#include <DbgHelp.h>
#include <MinHook.h>
#include <Objbase.h>
#include <Psapi.h>
#include <Urlmon.h>

#include <atomic>
#include <string>
#include <vector>

#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "urlmon.lib")

namespace
{
using DoesSupportFn = bool(__fastcall*)(void* self, unsigned long internalId);
using CreateFactoryFn = HRESULT(__fastcall*)(void* self, void* context, unsigned long internalId);
using CreateGipFn = HRESULT(__fastcall*)(void* context, unsigned long internalId);
using IsTsf3ProfileSupportedFn = bool(__fastcall*)(const wchar_t* clsid, const wchar_t* profileGuid);
using IsTsf3TipCapsFn = bool(__fastcall*)(void* self, unsigned long caps);

// Windows 11 (FrontierIME) layout:
//   langid @ 0x10, tipClsid @ 0x14, profileGuid @ 0x34
// Windows 10 21H2 / Server 2022 layout, verified from InputService memory:
//   langid @ 0x08, tipClsid @ 0x0C, category @ 0x1C, profileGuid @ 0x2C
struct ProfileView
{
    BYTE bytes[0x58];
};

std::atomic_bool g_applied{ false };
DoesSupportFn g_origDoesSupport = nullptr;
CreateFactoryFn g_origFactory = nullptr;
CreateGipFn g_origGip = nullptr;
IsTsf3ProfileSupportedFn g_origMsctfProfile = nullptr;
IsTsf3ProfileSupportedFn g_origInputProfile = nullptr;
IsTsf3TipCapsFn g_origIsTsf3Tip = nullptr;
const ProfileView* g_activeProfile = nullptr;

void Log(const wchar_t* text)
{
    OutputDebugStringW(text);
    OutputDebugStringW(L"\n");
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    std::wstring path = std::wstring(temp) + L"WeaselFluentTip3.log";
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        WriteFile(file, text, static_cast<DWORD>(wcslen(text) * sizeof(wchar_t)), &written, nullptr);
        const wchar_t nl[] = L"\r\n";
        WriteFile(file, nl, sizeof(nl) - sizeof(wchar_t), &written, nullptr);
        CloseHandle(file);
    }
}

bool GuidEquals(const GUID& a, const GUID& b)
{
    return IsEqualGUID(a, b) == TRUE;
}

bool IsOurClsidText(const wchar_t* text)
{
    if (!text) return false;
    wchar_t expected[39]{};
    StringFromGUID2(WeaselFluent::kTipClsid, expected, 39);
    return _wcsicmp(text, expected) == 0;
}

bool MatchProfileLayout(const BYTE* bytes, size_t langOff, size_t clsidOff, size_t profileOff)
{
    const LANGID langid = *reinterpret_cast<const LANGID*>(bytes + langOff);
    const GUID& clsid = *reinterpret_cast<const GUID*>(bytes + clsidOff);
    const GUID& profile = *reinterpret_cast<const GUID*>(bytes + profileOff);
    return langid == WeaselFluent::kLangId &&
        GuidEquals(clsid, WeaselFluent::kTipClsid) &&
        GuidEquals(profile, WeaselFluent::kProfileGuid);
}

bool IsOurProfileActive()
{
    if (!g_activeProfile)
        return false;
    ProfileView snapshot{};
    memcpy(&snapshot, g_activeProfile, sizeof(snapshot));
    return MatchProfileLayout(snapshot.bytes, 0x08, 0x0C, 0x2C) ||
        MatchProfileLayout(snapshot.bytes, 0x10, 0x14, 0x34);
}

void LogActiveProfile(const wchar_t* where, unsigned long internalId)
{
    wchar_t line[256]{};
    if (!g_activeProfile)
    {
        swprintf_s(line, L"[WeaselTIP3] %ls id=0x%08X active=null", where, internalId);
        Log(line);
        return;
    }
    ProfileView snapshot{};
    memcpy(&snapshot, g_activeProfile, sizeof(snapshot));
    const bool win10 = MatchProfileLayout(snapshot.bytes, 0x08, 0x0C, 0x2C);
    const size_t langOff = win10 ? 0x08 : 0x10;
    const size_t clsidOff = win10 ? 0x0C : 0x14;
    const size_t profileOff = win10 ? 0x2C : 0x34;
    const LANGID langid = *reinterpret_cast<const LANGID*>(snapshot.bytes + langOff);
    wchar_t clsid[39]{};
    wchar_t profile[39]{};
    StringFromGUID2(*reinterpret_cast<const GUID*>(snapshot.bytes + clsidOff), clsid, 39);
    StringFromGUID2(*reinterpret_cast<const GUID*>(snapshot.bytes + profileOff), profile, 39);
    swprintf_s(line, L"[WeaselTIP3] %ls id=0x%08X lang=%04X clsid=%ls profile=%ls ours=%d",
        where, internalId, langid, clsid, profile, IsOurProfileActive() ? 1 : 0);
    Log(line);
}

bool __fastcall HookDoesSupport(void* self, unsigned long internalId)
{
    LogActiveProfile(L"DoesActive", internalId);
    if (IsOurProfileActive())
    {
        Log(L"[WeaselTIP3] DoesActiveInputProfileSupportTSF3 -> true");
        return true;
    }
    return g_origDoesSupport ? g_origDoesSupport(self, internalId) : false;
}

HRESULT __fastcall HookFactoryCreate(void* self, void* context, unsigned long internalId)
{
    LogActiveProfile(L"CreateTsf3Processor", internalId);
    if (IsOurProfileActive())
    {
        Log(L"[WeaselTIP3] CreateTsf3Processor for WinUI profile");
        return WeaselCoreTextProcessorCreate(context, internalId);
    }
    return g_origFactory ? g_origFactory(self, context, internalId) : E_UNEXPECTED;
}

HRESULT __fastcall HookGipCreate(void* context, unsigned long internalId)
{
    if (IsOurProfileActive())
        return WeaselCoreTextProcessorCreate(context, internalId);
    return g_origGip ? g_origGip(context, internalId) : E_UNEXPECTED;
}

bool __fastcall HookMsctfProfileSupported(const wchar_t* clsid, const wchar_t* profileGuid)
{
    wchar_t line[192]{};
    swprintf_s(line, L"[WeaselTIP3] msctf IsTsf3ProfileSupported clsid=%ls ours=%d",
        clsid ? clsid : L"(null)", IsOurClsidText(clsid) ? 1 : 0);
    Log(line);
    if (IsOurClsidText(clsid))
        return true;
    return g_origMsctfProfile ? g_origMsctfProfile(clsid, profileGuid) : false;
}

bool __fastcall HookInputProfileSupported(const wchar_t* clsid, const wchar_t* profileGuid)
{
    wchar_t line[192]{};
    swprintf_s(line, L"[WeaselTIP3] InputService IsTsf3ProfileSupported clsid=%ls ours=%d",
        clsid ? clsid : L"(null)", IsOurClsidText(clsid) ? 1 : 0);
    Log(line);
    if (IsOurClsidText(clsid))
        return true;
    return g_origInputProfile ? g_origInputProfile(clsid, profileGuid) : false;
}

bool __fastcall HookIsTsf3Tip(void* self, unsigned long caps)
{
    if (IsOurProfileActive())
        return true;
    if (g_origIsTsf3Tip)
        return g_origIsTsf3Tip(self, caps);
    return (caps & 0x40000000u) != 0;
}

std::wstring ModulePath(HMODULE module)
{
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(module, path, MAX_PATH);
    return path;
}

void EnsurePdbBeside(const std::wstring& imagePath, const wchar_t* pdbName)
{
    std::wstring dir = imagePath;
    const auto slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos)
        dir.resize(slash);
    const std::wstring dest = dir + L"\\" + pdbName;
    if (GetFileAttributesW(dest.c_str()) != INVALID_FILE_ATTRIBUTES)
        return;
}

void* Resolve(HANDLE process, DWORD64 base, const wchar_t* name)
{
    BYTE buffer[sizeof(SYMBOL_INFOW) + MAX_SYM_NAME * sizeof(wchar_t)]{};
    auto* info = reinterpret_cast<SYMBOL_INFOW*>(buffer);
    info->SizeOfStruct = sizeof(SYMBOL_INFOW);
    info->MaxNameLen = MAX_SYM_NAME;
    if (SymFromNameW(process, name, info) && info->Address >= base)
        return reinterpret_cast<void*>(info->Address);

    struct Ctx { const wchar_t* leaf; DWORD64 addr; wchar_t selected[256]; } ctx{ name, 0, {} };
    std::wstring mask = std::wstring(L"*") + name + L"*";
    SymEnumSymbolsW(
        process, base, mask.c_str(),
        [](PSYMBOL_INFOW sym, ULONG, PVOID user) -> BOOL {
            auto* ctx = static_cast<Ctx*>(user);
            if (wcsstr(sym->Name, ctx->leaf) == nullptr)
                return TRUE;
            if (wcsstr(sym->Name, L"dtor") || wcsstr(sym->Name, L"catch"))
                return TRUE;
            ctx->addr = sym->Address;
            wcsncpy_s(ctx->selected, sym->Name, _TRUNCATE);
            return FALSE;
        },
        &ctx);
    return ctx.addr ? reinterpret_cast<void*>(ctx.addr) : nullptr;
}

DWORD64 LoadSymbols(HANDLE process, HMODULE module)
{
    MODULEINFO info{};
    GetModuleInformation(process, module, &info, sizeof(info));
    const std::wstring path = ModulePath(module);
    const DWORD64 base = SymLoadModuleExW(
        process, nullptr, path.c_str(), nullptr,
        reinterpret_cast<DWORD64>(module), info.SizeOfImage, nullptr, 0);
    IMAGEHLP_MODULEW64 moduleInfo{};
    moduleInfo.SizeOfStruct = sizeof(moduleInfo);
    wchar_t line[512]{};
    if (base && SymGetModuleInfoW64(process, base, &moduleInfo))
    {
        swprintf_s(line, L"[WeaselTIP3] symbols %ls base=%p type=%d pdb=%ls",
            path.c_str(), reinterpret_cast<void*>(base), static_cast<int>(moduleInfo.SymType), moduleInfo.LoadedPdbName);
    }
    else
    {
        swprintf_s(line, L"[WeaselTIP3] SymLoadModuleEx failed %ls err=%lu size=%lu",
            path.c_str(), GetLastError(), info.SizeOfImage);
    }
    Log(line);
    return base;
}

HRESULT HookOne(void* target, void* detour, void** original)
{
    if (!target)
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    if (MH_CreateHook(target, detour, original) != MH_OK)
        return E_FAIL;
    if (MH_EnableHook(target) != MH_OK)
        return E_FAIL;
    return S_OK;
}
}

extern "C" __declspec(dllexport) HRESULT WINAPI StartWeaselTsf3Hooks()
{
    if (g_applied.exchange(true))
        return S_FALSE;

    HMODULE input = GetModuleHandleW(L"InputService.dll");
    HMODULE msctf = GetModuleHandleW(L"msctf.dll");
    if (!input)
        return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);

    HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS);
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    std::wstring cache = std::wstring(temp) + L"WeaselFluentSymbols";
    CreateDirectoryW(cache.c_str(), nullptr);
    auto downloadPdb = [&](HMODULE module, const wchar_t* pdbName) {
        const std::wstring dest = cache + L"\\" + pdbName;
        if (GetFileAttributesW(dest.c_str()) != INVALID_FILE_ATTRIBUTES)
            return;
        wchar_t imagePath[MAX_PATH]{};
        GetModuleFileNameW(module, imagePath, MAX_PATH);
        HANDLE file = CreateFileW(imagePath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return;
        const DWORD size = GetFileSize(file, nullptr);
        std::vector<BYTE> image(size);
        DWORD read = 0;
        ReadFile(file, image.data(), size, &read, nullptr);
        CloseHandle(file);
        if (read < sizeof(IMAGE_DOS_HEADER))
            return;
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image.data());
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image.data() + dos->e_lfanew);
        const auto& debugDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
        auto* section = IMAGE_FIRST_SECTION(nt);
        DWORD debugOff = 0;
        for (UINT i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
        {
            if (debugDir.VirtualAddress >= section->VirtualAddress &&
                debugDir.VirtualAddress < section->VirtualAddress + section->SizeOfRawData)
            {
                debugOff = section->PointerToRawData + (debugDir.VirtualAddress - section->VirtualAddress);
                break;
            }
        }
        if (!debugOff)
            return;
        auto* debug = reinterpret_cast<IMAGE_DEBUG_DIRECTORY*>(image.data() + debugOff);
        if (debug->Type != IMAGE_DEBUG_TYPE_CODEVIEW)
            return;
        BYTE* cv = image.data() + debug->PointerToRawData;
        if (memcmp(cv, "RSDS", 4) != 0)
            return;
        GUID guid{};
        memcpy(&guid, cv + 4, sizeof(GUID));
        const DWORD age = *reinterpret_cast<DWORD*>(cv + 20);
        wchar_t guidText[80]{};
        swprintf_s(guidText, L"%08X%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X%X",
            guid.Data1, guid.Data2, guid.Data3,
            guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3],
            guid.Data4[4], guid.Data4[5], guid.Data4[6], guid.Data4[7], age);
        const std::wstring url = std::wstring(L"https://msdl.microsoft.com/download/symbols/") + pdbName + L"/" + guidText + L"/" + pdbName;
        URLDownloadToFileW(nullptr, url.c_str(), dest.c_str(), 0, nullptr);
    };
    downloadPdb(input, L"InputService.pdb");
    if (msctf)
        downloadPdb(msctf, L"msctf.pdb");
    std::wstring sympath = cache + L";srv*" + cache + L"*https://msdl.microsoft.com/download/symbols";
    if (!SymInitializeW(process, sympath.c_str(), FALSE))
    {
        Log(L"[WeaselTIP3] SymInitializeW failed");
        return HRESULT_FROM_WIN32(GetLastError());
    }

    const DWORD64 inputBase = LoadSymbols(process, input);
    if (!inputBase)
        Log(L"[WeaselTIP3] failed to load InputService symbols");
    DWORD64 msctfBase = 0;
    if (msctf)
        msctfBase = LoadSymbols(process, msctf);

    void* doesSupport = Resolve(process, inputBase, L"KeyEventProcessor::DoesActiveInputProfileSupportTSF3");
    void* factory = Resolve(process, inputBase, L"InputServiceFactory::CreateTsf3Processor");
    void* gip = Resolve(process, inputBase, L"GipFactory::CreateTsf3Processor");
    void* inputProfile = Resolve(process, inputBase, L"Tsf3OverrideUtil::IsTsf3ProfileSupported");
    void* active = Resolve(process, inputBase, L"KeyEventProcessor::s_activeInputProfile");
    void* msctfProfile = msctfBase ? Resolve(process, msctfBase, L"Tsf3OverrideUtil::IsTsf3ProfileSupported") : nullptr;
    void* isTsf3Tip = nullptr;
    if (msctfBase)
    {
        struct TipCtx { void* capsOverload; } tipCtx{ nullptr };
        SymEnumSymbolsW(
            process, msctfBase, L"*IsTsf3TIP*",
            [](PSYMBOL_INFOW sym, ULONG, PVOID user) -> BOOL {
                auto* ctx = static_cast<TipCtx*>(user);
                auto* bytes = reinterpret_cast<const BYTE*>(sym->Address);
                // Caps overload starts with bt edx, 0x1e.
                if (bytes[0] == 0x0F && bytes[1] == 0xBA && bytes[2] == 0xE2 && bytes[3] == 0x1E)
                    ctx->capsOverload = reinterpret_cast<void*>(sym->Address);
                return TRUE;
            },
            &tipCtx);
        isTsf3Tip = tipCtx.capsOverload;
    }

    g_activeProfile = static_cast<const ProfileView*>(active);

    if (MH_Initialize() != MH_OK)
        return E_FAIL;

    HRESULT hr = S_OK;
    wchar_t line[256]{};
    swprintf_s(line, L"[WeaselTIP3] does=%p factory=%p gip=%p inputProfile=%p msctfProfile=%p tip=%p active=%p",
        doesSupport, factory, gip, inputProfile, msctfProfile, isTsf3Tip, active);
    Log(line);
    if (FAILED(HookOne(doesSupport, reinterpret_cast<void*>(&HookDoesSupport), reinterpret_cast<void**>(&g_origDoesSupport))))
    {
        Log(L"[WeaselTIP3] hook DoesActive failed");
        hr = E_FAIL;
    }
    if (FAILED(HookOne(factory, reinterpret_cast<void*>(&HookFactoryCreate), reinterpret_cast<void**>(&g_origFactory))))
    {
        Log(L"[WeaselTIP3] hook CreateTsf3Processor failed");
        hr = E_FAIL;
    }
    if (gip)
        HookOne(gip, reinterpret_cast<void*>(&HookGipCreate), reinterpret_cast<void**>(&g_origGip));
    if (inputProfile)
        HookOne(inputProfile, reinterpret_cast<void*>(&HookInputProfileSupported), reinterpret_cast<void**>(&g_origInputProfile));
    if (msctfProfile)
        HookOne(msctfProfile, reinterpret_cast<void*>(&HookMsctfProfileSupported), reinterpret_cast<void**>(&g_origMsctfProfile));
    if (isTsf3Tip)
        HookOne(isTsf3Tip, reinterpret_cast<void*>(&HookIsTsf3Tip), reinterpret_cast<void**>(&g_origIsTsf3Tip));

    Log(L"[WeaselTIP3] hooks installed for Win10/Win11 TSF3 admission");
    return hr;
}

extern "C" __declspec(dllexport) HRESULT WINAPI StopWeaselTsf3Hooks()
{
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
    g_applied.store(false);
    return S_OK;
}
