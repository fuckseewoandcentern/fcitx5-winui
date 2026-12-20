#include "core_text.h"

#include <Windows.h>

extern "C" HRESULT WINAPI StartWeaselTsf3Hooks();

namespace
{
DWORD WINAPI HookThread(LPVOID)
{
    for (int i = 0; i < 50; ++i)
    {
        if (GetModuleHandleW(L"InputService.dll") && GetModuleHandleW(L"msctf.dll"))
            break;
        Sleep(100);
    }
    StartWeaselTsf3Hooks();
    return 0;
}

bool IsCtfmon()
{
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    return _wcsicmp(name, L"ctfmon.exe") == 0;
}
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(instance);
        if (IsCtfmon())
        {
            HANDLE thread = CreateThread(nullptr, 0, HookThread, nullptr, 0, nullptr);
            if (thread) CloseHandle(thread);
        }
    }
    return TRUE;
}

extern "C" __declspec(dllexport) HRESULT WINAPI CreateWeaselTsf3Processor(void* context, unsigned long internalId)
{
    return WeaselCoreTextProcessorCreate(context, internalId);
}
