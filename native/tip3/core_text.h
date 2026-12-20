#pragma once

#include <Windows.h>

HRESULT WeaselCoreTextProcessorCreate(void* context, unsigned long internalId);
void WeaselConfigureTextInputStateAdapter(void* factory);
