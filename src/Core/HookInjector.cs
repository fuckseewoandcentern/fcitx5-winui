using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

namespace WeaselFluent.Core;

public static class HookInjector
{
    const uint ProcessAll = 0x001F0FFF;
    const uint MemCommit = 0x1000;
    const uint MemReserve = 0x2000;
    const uint PageReadWrite = 0x04;
    const uint MemRelease = 0x8000;

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr OpenProcess(uint access, bool inherit, int pid);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr VirtualAllocEx(IntPtr process, IntPtr addr, UIntPtr size, uint type, uint protect);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool WriteProcessMemory(IntPtr process, IntPtr addr, byte[] buffer, UIntPtr size, out UIntPtr written);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr CreateRemoteThread(IntPtr process, IntPtr attr, UIntPtr stack, IntPtr start, IntPtr param, uint flags, out uint tid);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern uint WaitForSingleObject(IntPtr handle, uint ms);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool VirtualFreeEx(IntPtr process, IntPtr addr, UIntPtr size, uint type);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool CloseHandle(IntPtr handle);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr GetModuleHandle(string name);

    [DllImport("kernel32.dll", CharSet = CharSet.Ansi, ExactSpelling = true)]
    static extern IntPtr GetProcAddress(IntPtr module, string name);

    public static int FindCurrentSessionProcess(string exeName)
    {
        var session = Process.GetCurrentProcess().SessionId;
        foreach (var process in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(exeName)))
        {
            try
            {
                if (process.SessionId == session)
                    return process.Id;
            }
            catch
            {
                // Access denied for some processes is expected.
            }
        }
        return 0;
    }

    public static void InjectTip3(string dllPath)
    {
        if (!File.Exists(dllPath))
            throw new FileNotFoundException("TSF3 hook DLL is missing.", dllPath);

        InjectInto(dllPath, "ctfmon.exe", required: true);
        var staged = StageForTouchKeyboard(dllPath);
        InjectInto(staged, "TextInputHost.exe", required: false);
        InjectInto(staged, "TabTip.exe", required: false);
    }

    static string StageForTouchKeyboard(string dllPath)
    {
        // TextInputHost runs in an AppContainer and cannot load a DLL from the build output.
        var dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData), "WeaselFluent");
        Directory.CreateDirectory(dir);
        var dest = Path.Combine(dir, Path.GetFileName(dllPath));
        try
        {
            File.Copy(dllPath, dest, true);
        }
        catch (Exception) when (File.Exists(dest))
        {
            // The touch keyboard may already have the staged DLL loaded.
        }
        if (!File.Exists(dest))
            return dllPath;
        GrantAppContainerRead(dir);
        GrantAppContainerRead(dest);
        return dest;
    }

    static void GrantAppContainerRead(string path)
    {
        try
        {
            var start = new ProcessStartInfo
            {
                FileName = "icacls.exe",
                Arguments = "\"" + path + "\" /grant *S-1-15-2-1:(OI)(CI)RX",
                UseShellExecute = false,
                CreateNoWindow = true,
            };
            using var process = Process.Start(start);
            process?.WaitForExit(5000);
        }
        catch
        {
            // Injection still proceeds; LoadLibrary reports the failure.
        }
    }

    static void InjectInto(string dllPath, string exeName, bool required)
    {
        var pid = FindCurrentSessionProcess(exeName);
        if (pid == 0)
        {
            if (required)
                throw new InvalidOperationException(exeName + " is not running in this session.");
            return;
        }

        var process = OpenProcess(ProcessAll, false, pid);
        if (process == IntPtr.Zero)
        {
            var error = Marshal.GetLastWin32Error();
            if (!required)
                return;
            if (error == 5)
                throw new InvalidOperationException("OpenProcess(" + exeName + ") failed: 5. 需要以管理员身份注入 TSF3 hook。");
            throw new InvalidOperationException("OpenProcess(" + exeName + ") failed: " + error);
        }

        var bytes = Encoding.Unicode.GetBytes(dllPath + "\0");
        var remote = VirtualAllocEx(process, IntPtr.Zero, (UIntPtr)bytes.Length, MemCommit | MemReserve, PageReadWrite);
        if (remote == IntPtr.Zero)
            throw new InvalidOperationException("VirtualAllocEx failed: " + Marshal.GetLastWin32Error());

        try
        {
            if (!WriteProcessMemory(process, remote, bytes, (UIntPtr)bytes.Length, out _))
                throw new InvalidOperationException("WriteProcessMemory failed: " + Marshal.GetLastWin32Error());

            var loadLibrary = GetProcAddress(GetModuleHandle("kernel32.dll"), "LoadLibraryW");
            var thread = CreateRemoteThread(process, IntPtr.Zero, UIntPtr.Zero, loadLibrary, remote, 0, out _);
            if (thread == IntPtr.Zero)
                throw new InvalidOperationException("CreateRemoteThread failed: " + Marshal.GetLastWin32Error());
            WaitForSingleObject(thread, 15000);
            CloseHandle(thread);
        }
        finally
        {
            VirtualFreeEx(process, remote, UIntPtr.Zero, MemRelease);
            CloseHandle(process);
        }
    }
}
