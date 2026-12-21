#include "core_text.h"

#include <Windows.h>

extern "C" HRESULT WINAPI StartWeaselTsf3Hooks();
extern "C" HRESULT WINAPI StartWeaselTouchKeyboardHook();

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

const wchar_t* HostExeName()
{
    static wchar_t name[MAX_PATH]{};
    if (name[0] == L'\0')
    {
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        const wchar_t* slash = wcsrchr(path, L'\\');
        wcsncpy_s(name, slash ? slash + 1 : path, _TRUNCATE);
    }
    return name;
}

bool IsCtfmon()
{
    return _wcsicmp(HostExeName(), L"ctfmon.exe") == 0;
}

bool IsTouchKeyboardHost()
{
    return _wcsicmp(HostExeName(), L"TextInputHost.exe") == 0 ||
        _wcsicmp(HostExeName(), L"TabTip.exe") == 0;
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
        else if (IsTouchKeyboardHost())
        {
            StartWeaselTouchKeyboardHook();
        }
    }
    return TRUE;
}

extern "C" __declspec(dllexport) HRESULT WINAPI CreateWeaselTsf3Processor(void* context, unsigned long internalId)
{
    return WeaselCoreTextProcessorCreate(context, internalId);
}
