#pragma once

#include "Protocol.h"

namespace WeaselFluent
{
bool SendRequest(const KeyRequest& request, KeyResponse& response);
bool EnsureHostRunning();
}
