using Microsoft.Win32;
using System.Runtime.InteropServices;
using WeaselFluent.Shared;

namespace WeaselFluent.Core;

public static class TsfRegistration
{
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr LoadLibrary(string path);

    [DllImport("kernel32.dll", CharSet = CharSet.Ansi, ExactSpelling = true)]
    static extern IntPtr GetProcAddress(IntPtr module, string name);

    [DllImport("input.dll", CharSet = CharSet.Unicode)]
    static extern bool InstallLayoutOrTip(string psz, uint dwFlags);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    delegate int DllRegisterServerFn();

    public static void Register(string hostExe, string tipDll)
    {
        if (!File.Exists(tipDll))
            throw new FileNotFoundException("TIP DLL not found", tipDll);

        var module = LoadLibrary(tipDll);
        if (module == IntPtr.Zero)
            throw new InvalidOperationException("LoadLibrary TIP failed: " + Marshal.GetLastWin32Error());
        var proc = GetProcAddress(module, "DllRegisterServer");
        if (proc == IntPtr.Zero)
            throw new InvalidOperationException("DllRegisterServer missing");
        var register = Marshal.GetDelegateForFunctionPointer<DllRegisterServerFn>(proc);
        var hr = register();
        if (hr < 0)
            throw new InvalidOperationException("DllRegisterServer failed: 0x" + hr.ToString("X8"));

        var clsid = @"Software\Classes\CLSID\" + Ids.TipClsid.ToString("B");
        using (var local = Registry.LocalMachine.CreateSubKey(clsid + @"\LocalServer32"))
            local!.SetValue(null, "\"" + hostExe + "\" -Embedding");

        RegisterExtraCategories();

        var tip = $"0x{Ids.LangId:X4}:{Ids.TipClsid:B}{Ids.ProfileGuid:B}";
        InstallLayoutOrTip(tip, 0);

        using var key = Registry.CurrentUser.CreateSubKey(@"Software\WeaselFluentWinUI");
        key?.SetValue("HostPath", hostExe);
        key?.SetValue("Tsf3Active", 1, RegistryValueKind.DWord);
    }

    public static void Unregister(string tipDll)
    {
        if (File.Exists(tipDll))
        {
            var module = LoadLibrary(tipDll);
            var proc = module == IntPtr.Zero ? IntPtr.Zero : GetProcAddress(module, "DllUnregisterServer");
            if (proc != IntPtr.Zero)
            {
                var unregister = Marshal.GetDelegateForFunctionPointer<DllRegisterServerFn>(proc);
                unregister();
            }
        }
        Registry.LocalMachine.DeleteSubKeyTree(@"Software\Classes\CLSID\" + Ids.TipClsid.ToString("B"), false);
    }

    static void RegisterExtraCategories()
    {
        var tip = Ids.TipClsid.ToString("B");
        foreach (var cat in new[] { Ids.CatLocalServer, Ids.CatTsf3, Ids.CatDualMode, Ids.CatImmersive, Ids.CatComless })
        {
            var path = $@"SOFTWARE\Microsoft\CTF\TIP\{tip}\Category\Category\{cat.ToString("B")}\{tip}";
            using var key = Registry.LocalMachine.CreateSubKey(path);
            var item = $@"SOFTWARE\Microsoft\CTF\TIP\{tip}\Category\Item\{tip}\{cat.ToString("B")}";
            using var itemKey = Registry.LocalMachine.CreateSubKey(item);
        }
    }
}
