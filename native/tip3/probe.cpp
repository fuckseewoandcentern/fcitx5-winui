#include "Protocol.h"

#include <DbgHelp.h>
#include <Psapi.h>
#include <Urlmon.h>
#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "urlmon.lib")

namespace WeaselFluent
{
struct ProbeReport
{
    DWORD build = 0;
    bool serverSku = false;
    bool inputServicePresent = false;
    bool hasDoesSupportTsf3 = false;
    bool hasInputServiceFactoryCreate = false;
    bool hasGipFactoryCreate = false;
    bool hasActiveProfile = false;
    bool hasTextInputStateAdapterCreate = false;
    bool tsf3InWin32FeatureHint = false;
    std::wstring inputServiceVersion;
    std::wstring summary;
};

namespace
{
std::wstring FileVersion(const wchar_t* path)
{
    DWORD handle = 0;
    const DWORD size = GetFileVersionInfoSizeW(path, &handle);
    if (!size) return L"";
    std::vector<BYTE> data(size);
    if (!GetFileVersionInfoW(path, 0, size, data.data()))
        return L"";
    VS_FIXEDFILEINFO* info = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) || !info)
        return L"";
    wchar_t text[64]{};
    swprintf_s(
        text, L"%u.%u.%u.%u",
        HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
        HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
    return text;
}

std::wstring PdbCacheDir()
{
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    std::wstring dir = std::wstring(temp) + L"WeaselFluentSymbols";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

bool EnsurePdb(const wchar_t* imagePath, const wchar_t* pdbName)
{
    const std::wstring cache = PdbCacheDir();
    const std::wstring dest = cache + L"\\" + pdbName;
    if (GetFileAttributesW(dest.c_str()) != INVALID_FILE_ATTRIBUTES)
        return true;

    HANDLE file = CreateFileW(imagePath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    const DWORD size = GetFileSize(file, nullptr);
    std::vector<BYTE> image(size);
    DWORD read = 0;
    ReadFile(file, image.data(), size, &read, nullptr);
    CloseHandle(file);
    if (read < sizeof(IMAGE_DOS_HEADER))
        return false;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image.data());
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image.data() + dos->e_lfanew);
    const auto& debugDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    if (!debugDir.VirtualAddress)
        return false;

    auto rvaToOff = [&](DWORD rva) -> DWORD {
        auto* section = IMAGE_FIRST_SECTION(nt);
        for (UINT i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
        {
            if (rva >= section->VirtualAddress && rva < section->VirtualAddress + std::max(section->Misc.VirtualSize, section->SizeOfRawData))
                return section->PointerToRawData + (rva - section->VirtualAddress);
        }
        return 0;
    };

    const DWORD debugOff = rvaToOff(debugDir.VirtualAddress);
    if (!debugOff)
        return false;
    auto* debug = reinterpret_cast<IMAGE_DEBUG_DIRECTORY*>(image.data() + debugOff);
    if (debug->Type != IMAGE_DEBUG_TYPE_CODEVIEW)
        return false;
    BYTE* cv = image.data() + debug->PointerToRawData;
    if (memcmp(cv, "RSDS", 4) != 0)
        return false;
    GUID guid{};
    memcpy(&guid, cv + 4, sizeof(GUID));
    const DWORD age = *reinterpret_cast<DWORD*>(cv + 20);
    wchar_t guidText[64]{};
    swprintf_s(
        guidText,
        L"%08X%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X%X",
        guid.Data1, guid.Data2, guid.Data3,
        guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3],
        guid.Data4[4], guid.Data4[5], guid.Data4[6], guid.Data4[7], age);
    const std::wstring url = std::wstring(L"https://msdl.microsoft.com/download/symbols/") + pdbName + L"/" + guidText + L"/" + pdbName;
    return URLDownloadToFileW(nullptr, url.c_str(), dest.c_str(), 0, nullptr) == S_OK;
}

bool PdbContains(const wchar_t* imagePath, const char* needle)
{
    const wchar_t* pdbName = wcsstr(imagePath, L"msctf") ? L"msctf.pdb" : L"InputService.pdb";
    EnsurePdb(imagePath, pdbName);
    HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS);
    const std::wstring cache = PdbCacheDir();
    if (!SymInitializeW(process, cache.c_str(), FALSE))
        return false;
    const DWORD64 base = SymLoadModuleExW(process, nullptr, imagePath, nullptr, 0, 0, nullptr, 0);
    bool found = false;
    if (base)
    {
        struct Ctx { const char* needle; bool found; } ctx{ needle, false };
        SymEnumSymbolsW(
            process, base, nullptr,
            [](PSYMBOL_INFOW info, ULONG, PVOID user) -> BOOL {
                auto* ctx = static_cast<Ctx*>(user);
                char name[512]{};
                WideCharToMultiByte(CP_UTF8, 0, info->Name, -1, name, 512, nullptr, nullptr);
                if (strstr(name, ctx->needle) != nullptr)
                {
                    ctx->found = true;
                    return FALSE;
                }
                return TRUE;
            },
            &ctx);
        found = ctx.found;
        SymUnloadModule64(process, base);
    }
    SymCleanup(process);
    return found;
}

bool ImageContainsAscii(const wchar_t* path, const char* needle)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    const DWORD size = GetFileSize(file, nullptr);
    std::vector<char> data(size);
    DWORD read = 0;
    const BOOL ok = ReadFile(file, data.data(), size, &read, nullptr);
    CloseHandle(file);
    if (!ok) return false;
    const std::string hay(data.begin(), data.end());
    return hay.find(needle) != std::string::npos;
}
}

ProbeReport ProbeTsf3Environment()
{
    ProbeReport report;
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOEXW vi{ sizeof(vi) };
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll"))
    {
        auto rtl = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
        if (rtl)
            rtl(reinterpret_cast<OSVERSIONINFOW*>(&vi));
    }
    report.build = vi.dwBuildNumber;
    report.serverSku = vi.wProductType != VER_NT_WORKSTATION;
    if (report.build == 0)
    {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &key) == ERROR_SUCCESS)
        {
            wchar_t buildText[32]{};
            DWORD size = sizeof(buildText);
            if (RegGetValueW(key, nullptr, L"CurrentBuildNumber", RRF_RT_REG_SZ, nullptr, buildText, &size) == ERROR_SUCCESS)
                report.build = static_cast<DWORD>(_wtoi(buildText));
            RegCloseKey(key);
        }
    }

    wchar_t sys[MAX_PATH]{};
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring inputService = std::wstring(sys) + L"\\InputService.dll";
    report.inputServicePresent = GetFileAttributesW(inputService.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (report.inputServicePresent)
    {
        report.inputServiceVersion = FileVersion(inputService.c_str());
        report.hasDoesSupportTsf3 = ImageContainsAscii(inputService.c_str(), "DoesActiveInputProfileSupportTSF3") ||
            PdbContains(inputService.c_str(), "DoesActiveInputProfileSupportTSF3");
        report.hasInputServiceFactoryCreate = PdbContains(inputService.c_str(), "InputServiceFactory::CreateTsf3Processor") ||
            PdbContains(inputService.c_str(), "?CreateTsf3Processor@InputServiceFactory@@");
        report.hasGipFactoryCreate = PdbContains(inputService.c_str(), "GipFactory::CreateTsf3Processor") ||
            PdbContains(inputService.c_str(), "?CreateTsf3Processor@GipFactory@@");
        report.hasActiveProfile = PdbContains(inputService.c_str(), "s_activeInputProfile");
        report.hasTextInputStateAdapterCreate = ImageContainsAscii(inputService.c_str(), "TextInputStateAdapterCreate");
        report.tsf3InWin32FeatureHint = ImageContainsAscii(inputService.c_str(), "TSF3inWin32") ||
            PdbContains(inputService.c_str(), "Feature_TSF3inWin32");
    }

    std::wstringstream ss;
    ss << L"Windows build " << report.build
       << (report.serverSku ? L" (server SKU)" : L" (client SKU)") << L"\r\n";
    ss << L"InputService.dll: " << (report.inputServicePresent ? report.inputServiceVersion : L"missing") << L"\r\n";
    ss << L"DoesActiveInputProfileSupportTSF3: " << (report.hasDoesSupportTsf3 ? L"yes" : L"no") << L"\r\n";
    ss << L"InputServiceFactory::CreateTsf3Processor: " << (report.hasInputServiceFactoryCreate ? L"yes" : L"no") << L"\r\n";
    ss << L"GipFactory::CreateTsf3Processor: " << (report.hasGipFactoryCreate ? L"yes" : L"no") << L"\r\n";
    ss << L"KeyEventProcessor::s_activeInputProfile: " << (report.hasActiveProfile ? L"yes" : L"no") << L"\r\n";
    ss << L"TextInputStateAdapterCreate: " << (report.hasTextInputStateAdapterCreate ? L"yes" : L"no") << L"\r\n";
    ss << L"Feature_TSF3inWin32 hint: " << (report.tsf3InWin32FeatureHint ? L"yes" : L"no") << L"\r\n";
    if (report.build < 22000)
    {
        ss << L"Win10-family diagnosis: TSF3 category registration can succeed, but\r\n"
           << L"IsTsf3ProfileSupported allowlists Microsoft CLSIDs and CreateTsf3Processor\r\n"
           << L"only constructs processors for families 0xA/0xC/0xD. A Win11 hook that\r\n"
           << L"matches hardcoded internalId 0x00180804 will register the profile and then\r\n"
           << L"fail to admit it. Fix by hooking IsTsf3ProfileSupported, DoesActive, and\r\n"
           << L"both CreateTsf3Processor entry points, keyed off the active profile identity.\r\n";
        if (report.hasGipFactoryCreate && report.hasInputServiceFactoryCreate)
        {
            ss << L"This InputService exposes both GipFactory (static) and InputServiceFactory\r\n"
               << L"(instance) CreateTsf3Processor entry points.\r\n";
        }
        if (report.serverSku)
        {
            ss << L"Server SKU also runs Tsf3OverrideUtil::IsRunningOnServerSku checks.\r\n";
        }
    }
    report.summary = ss.str();
    return report;
}
}
