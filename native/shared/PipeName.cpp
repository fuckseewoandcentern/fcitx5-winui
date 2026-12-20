#include "Protocol.h"

#include <cstdio>

namespace WeaselFluent
{
void BuildPipeName(wchar_t (&name)[128])
{
    DWORD sessionId = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sessionId);
    swprintf_s(name, L"\\\\.\\pipe\\WeaselFluent.WinUI.v1.Session%lu", sessionId);
}
}
