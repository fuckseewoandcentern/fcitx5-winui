$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat"
cmd /c "`"$vcvars`" && cmake -S `"$root\native`" -B `"$root\build\native`" -A x64 && cmake --build `"$root\build\native`" --config Release"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
dotnet build "$root\src\Host\WeaselFluent.Host.csproj" -c Release -p:Platform=x64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$out = Join-Path $root "src\Host\bin\x64\Release\net8.0-windows10.0.19041.0\win-x64"
Copy-Item "$root\build\native\bin\WeaselFluent.Tip.dll" $out -Force
Copy-Item "$root\build\native\bin\WeaselFluent.Tip3.dll" $out -Force
Copy-Item "$root\build\native\bin\WeaselFluent.Probe.exe" $out -Force
Write-Host "Build output: $out"
