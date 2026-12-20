#include <Windows.h>
#include <iostream>
#include <string>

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
ProbeReport ProbeTsf3Environment();
}

int wmain()
{
    const auto report = WeaselFluent::ProbeTsf3Environment();
    std::wcout << report.summary;
    const bool win10Family = report.build < 22000;
    if (win10Family)
    {
        std::wcout << L"RESULT: Win10-family TSF3 admission is CLSID/family gated; hooks must cover IsTsf3ProfileSupported and both factories.\n";
        return 2;
    }
    std::wcout << L"RESULT: Windows 11 family; third-party TSF3 still requires InputService admission hooks.\n";
    return 0;
}
