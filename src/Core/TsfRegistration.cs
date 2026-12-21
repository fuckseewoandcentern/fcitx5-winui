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
        if (!File.Exists(hostExe))
            throw new FileNotFoundException("Host EXE not found", hostExe);

        CallTipExport(tipDll, "DllRegisterServer");

        var clsidKey = @"Software\Classes\CLSID\" + Ids.TipClsid.ToString("B");
        using (var local = Registry.LocalMachine.CreateSubKey(clsidKey + @"\LocalServer32"))
            local!.SetValue(null, "\"" + hostExe + "\"");
        using (var inproc = Registry.LocalMachine.CreateSubKey(clsidKey + @"\InprocServer32"))
        {
            inproc!.SetValue(null, tipDll);
            inproc.SetValue("ThreadingModel", "Apartment");
        }

        RegisterCategoriesForCurrentOs();

        var tip = TipString();
        if (!InstallLayoutOrTip(tip, 0))
            throw new InvalidOperationException("InstallLayoutOrTip failed: " + Marshal.GetLastWin32Error());

        // Enable the profile after the TIP is installed into the language list.
        CallTipExport(tipDll, "DllRegisterServer");
        AddToChineseLanguageList();

        using var key = Registry.CurrentUser.CreateSubKey(@"Software\WeaselFluentWinUI");
        key?.SetValue("HostPath", hostExe);
        key?.SetValue("TipPath", tipDll);
        key?.SetValue("Tsf3Active", 1, RegistryValueKind.DWord);
        key?.SetValue("RegisteredOsBuild", Environment.OSVersion.Version.Build, RegistryValueKind.DWord);
    }

    public static void Unregister(string tipDll)
    {
        try { InstallLayoutOrTip(TipString(), 1); } catch { }
        if (File.Exists(tipDll))
        {
            try { CallTipExport(tipDll, "DllUnregisterServer"); } catch { }
        }
        Registry.LocalMachine.DeleteSubKeyTree(@"Software\Classes\CLSID\" + Ids.TipClsid.ToString("B"), false);
        Registry.CurrentUser.DeleteSubKeyTree(@"Software\Classes\CLSID\" + Ids.TipClsid.ToString("B"), false);
    }

    public static string Verify()
    {
        var lines = new List<string>();
        var build = Environment.OSVersion.Version.Build;
        lines.Add($"OS build {build} ({(build >= 22000 ? "Windows 11" : "Windows 10")} TSF3 registration path)");

        var clsid = Ids.TipClsid.ToString("B");
        var tipKey = $@"SOFTWARE\Microsoft\CTF\TIP\{clsid}";
        lines.Add(KeyExists(Registry.LocalMachine, tipKey) ? "TIP profile key: yes" : "TIP profile key: no");

        foreach (var (name, guid) in RequiredCategories())
        {
            var path = $@"{tipKey}\Category\Category\{guid.ToString("B")}\{clsid}";
            lines.Add($"{name}: {(KeyExists(Registry.LocalMachine, path) ? "yes" : "no")}");
        }

        var local = Registry.LocalMachine.OpenSubKey($@"Software\Classes\CLSID\{clsid}\LocalServer32")?.GetValue(null) as string;
        var inproc = Registry.LocalMachine.OpenSubKey($@"Software\Classes\CLSID\{clsid}\InprocServer32")?.GetValue(null) as string;
        lines.Add("LocalServer32: " + (string.IsNullOrWhiteSpace(local) ? "missing" : local));
        lines.Add("InprocServer32: " + (string.IsNullOrWhiteSpace(inproc) ? "missing" : inproc));

        var tips = ReadChineseTips();
        lines.Add("Present in zh-Hans-CN input list: " + (tips.Any(t => t.Contains(Ids.TipClsid.ToString("B"), StringComparison.OrdinalIgnoreCase)) ? "yes" : "no"));
        return string.Join(Environment.NewLine, lines);
    }

    static void RegisterCategoriesForCurrentOs()
    {
        // Windows 10 21H2 and Windows 11 both need the same TSF3 capability set.
        // DualMode keeps the profile eligible on 21H2 while TSF3/LocalServer mark the OOP path.
        var tip = Ids.TipClsid.ToString("B");
        foreach (var cat in RequiredCategories().Select(c => c.Guid))
        {
            using var key = Registry.LocalMachine.CreateSubKey($@"SOFTWARE\Microsoft\CTF\TIP\{tip}\Category\Category\{cat.ToString("B")}\{tip}");
            using var item = Registry.LocalMachine.CreateSubKey($@"SOFTWARE\Microsoft\CTF\TIP\{tip}\Category\Item\{tip}\{cat.ToString("B")}");
        }
        using var itemRoot = Registry.LocalMachine.CreateSubKey($@"SOFTWARE\Microsoft\CTF\TIP\{tip}\Category\Item\{tip}");
        itemRoot?.SetValue("Description", "WeaselFluent.Host.exe");
    }

    static IEnumerable<(string Name, Guid Guid)> RequiredCategories()
    {
        yield return ("Keyboard", Ids.CatKeyboard);
        yield return ("ImmersiveSupport", Ids.CatImmersive);
        yield return ("SysTraySupport", Ids.CatSysTray);
        yield return ("UIElement", Ids.CatUiElement);
        yield return ("COMLESS", Ids.CatComless);
        yield return ("LocalServer", Ids.CatLocalServer);
        yield return ("TSF3", Ids.CatTsf3);
        yield return ("DualMode", Ids.CatDualMode);
        yield return ("SecureMode", Ids.CatSecureMode);
        yield return ("InputModeCompartment", Ids.CatInputModeCompartment);
    }

    static void CallTipExport(string tipDll, string export)
    {
        var module = LoadLibrary(tipDll);
        if (module == IntPtr.Zero)
            throw new InvalidOperationException("LoadLibrary TIP failed: " + Marshal.GetLastWin32Error());
        var proc = GetProcAddress(module, export);
        if (proc == IntPtr.Zero)
            throw new InvalidOperationException(export + " missing");
        var fn = Marshal.GetDelegateForFunctionPointer<DllRegisterServerFn>(proc);
        var hr = fn();
        if (hr < 0)
            throw new InvalidOperationException(export + " failed: 0x" + hr.ToString("X8"));
    }

    static void AddToChineseLanguageList()
    {
        var tip = TipString();
        var tips = ReadChineseTips();
        if (tips.Any(t => t.Equals(tip, StringComparison.OrdinalIgnoreCase)))
            return;
        tips.Add(tip);
        WriteChineseTips(tips);
    }

    static List<string> ReadChineseTips()
    {
        var result = new List<string>();
        using var key = Registry.CurrentUser.OpenSubKey(@"Control Panel\International\User Profile\zh-Hans-CN");
        if (key == null)
            return result;
        foreach (var name in key.GetValueNames())
        {
            if (key.GetValue(name) is string value && value.Contains(':'))
                result.Add(value);
        }
        if (result.Count == 0)
        {
            using var fallback = Registry.CurrentUser.OpenSubKey(@"Keyboard Layout\Preload");
            // Keep going; InstallLayoutOrTip is the primary path.
        }
        return result;
    }

    static void WriteChineseTips(List<string> tips)
    {
        using var key = Registry.CurrentUser.CreateSubKey(@"Control Panel\International\User Profile\zh-Hans-CN");
        if (key == null)
            return;
        for (int i = 0; i < tips.Count; i++)
            key.SetValue((i + 1).ToString("D4"), tips[i]);
    }

    static string TipString() => $"0804:{Ids.TipClsid:B}{Ids.ProfileGuid:B}";

    static bool KeyExists(RegistryKey root, string path)
    {
        using var key = root.OpenSubKey(path);
        return key != null;
    }
}
