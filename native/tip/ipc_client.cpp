#include "ipc_client.h"

#include <string>

namespace WeaselFluent
{
namespace
{
std::wstring HostPath()
{
    wchar_t path[MAX_PATH]{};
    DWORD size = sizeof(path);
    if (RegGetValueW(
            HKEY_CURRENT_USER,
            L"Software\\WeaselFluentWinUI",
            L"HostPath",
            RRF_RT_REG_SZ,
            nullptr,
            path,
            &size) == ERROR_SUCCESS &&
        path[0] != L'\0')
    {
        return path;
    }

    wchar_t module[MAX_PATH]{};
    GetModuleFileNameW(nullptr, module, MAX_PATH);
    std::wstring current = module;
    const auto slash = current.find_last_of(L"\\/");
    if (slash != std::wstring::npos)
        current.resize(slash + 1);
    current += L"WeaselFluent.Host.exe";
    return current;
}
}

bool EnsureHostRunning()
{
    wchar_t pipe[128]{};
    BuildPipeName(pipe);
    if (WaitNamedPipeW(pipe, 1))
        return true;

    const std::wstring host = HostPath();
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + host + L"\" --background";
    if (!CreateProcessW(host.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return WaitNamedPipeW(pipe, 1500) == TRUE;
}

bool SendRequest(const KeyRequest& request, KeyResponse& response)
{
    response = {};
    wchar_t pipe[128]{};
    BuildPipeName(pipe);

    DWORD bytesRead = 0;
    BOOL ok = CallNamedPipeW(
        pipe,
        const_cast<KeyRequest*>(&request),
        sizeof(request),
        &response,
        sizeof(response),
        &bytesRead,
        kPipeTimeoutMs);

    if (!ok && GetLastError() == ERROR_PIPE_BUSY)
    {
        WaitNamedPipeW(pipe, 100);
        ok = CallNamedPipeW(
            pipe,
            const_cast<KeyRequest*>(&request),
            sizeof(request),
            &response,
            sizeof(response),
            &bytesRead,
            kPipeTimeoutMs);
    }

    if (!ok && (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PIPE_NOT_CONNECTED))
    {
        if (EnsureHostRunning())
        {
            ok = CallNamedPipeW(
                pipe,
                const_cast<KeyRequest*>(&request),
                sizeof(request),
                &response,
                sizeof(response),
                &bytesRead,
                kPipeTimeoutMs);
        }
    }

    return ok && bytesRead >= sizeof(MessageHeader) && IsValidHeader(response.header);
}
}
