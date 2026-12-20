#include "Protocol.h"

namespace WeaselFluent
{
bool Tip3Send(const KeyRequest& request, KeyResponse& response)
{
    response = {};
    wchar_t pipe[128]{};
    BuildPipeName(pipe);
    DWORD read = 0;
    BOOL ok = CallNamedPipeW(
        pipe,
        const_cast<KeyRequest*>(&request),
        sizeof(request),
        &response,
        sizeof(response),
        &read,
        kPipeTimeoutMs);
    if (!ok && GetLastError() == ERROR_PIPE_BUSY)
    {
        WaitNamedPipeW(pipe, 80);
        ok = CallNamedPipeW(
            pipe,
            const_cast<KeyRequest*>(&request),
            sizeof(request),
            &response,
            sizeof(response),
            &read,
            kPipeTimeoutMs);
    }
    return ok && read >= sizeof(MessageHeader) && IsValidHeader(response.header);
}
}
