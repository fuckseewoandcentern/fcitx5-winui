using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32;

namespace WeaselFluent.Core;

public sealed class Tsf3Diagnostics
{
    public int Build { get; init; }
    public bool ServerSku { get; init; }
    public bool Win10Family => Build > 0 && Build < 22000;
    public bool InputServicePresent { get; init; }
    public bool HasDoesSupportTsf3 { get; init; }
    public bool HasInputServiceFactory { get; init; }
    public bool HasGipFactory { get; init; }
    public bool HasTsf3InWin32 { get; init; }
    public string InputServiceVersion { get; init; } = "";
    public string Summary { get; init; } = "";

    public static Tsf3Diagnostics Collect()
    {
        var build = Environment.OSVersion.Version.Build;
        var server = IsServerSku();
        var system = Environment.SystemDirectory;
        var inputService = Path.Combine(system, "InputService.dll");
        var present = File.Exists(inputService);
        var version = present ? FileVersionInfo.GetVersionInfo(inputService).FileVersion ?? "" : "";
        var ascii = present ? File.ReadAllBytes(inputService) : Array.Empty<byte>();
        bool Contains(string text) => present && IndexOf(ascii, Encoding.ASCII.GetBytes(text)) >= 0;

        var pdb = ProbePdb(inputService);
        var report = new Tsf3Diagnostics
        {
            Build = build,
            ServerSku = server,
            InputServicePresent = present,
            HasDoesSupportTsf3 = Contains("DoesActiveInputProfileSupportTSF3") || pdb.DoesSupport || PdbFileContains("InputService.pdb", "DoesActiveInputProfileSupportTSF3"),
            HasInputServiceFactory = pdb.InputServiceFactory
                || PdbFileContains("InputService.pdb", "InputServiceFactory::CreateTsf3Processor")
                || PdbFileContains("InputService.pdb", "CreateTsf3Processor@InputServiceFactory"),
            HasGipFactory = pdb.GipFactory
                || PdbFileContains("InputService.pdb", "GipFactory::CreateTsf3Processor")
                || PdbFileContains("InputService.pdb", "CreateTsf3Processor@GipFactory"),
            HasTsf3InWin32 = Contains("TSF3inWin32") || pdb.Tsf3InWin32 || PdbFileContains("InputService.pdb", "TSF3inWin32"),
            InputServiceVersion = version,
        };

        var sb = new StringBuilder();
        sb.AppendLine($"系统版本 {build}（{(server ? "服务器" : "客户端")}）");
        sb.AppendLine($"InputService.dll：{(present ? version : "缺失")}");
        sb.AppendLine($"DoesActiveInputProfileSupportTSF3：{YesNo(report.HasDoesSupportTsf3)}");
        sb.AppendLine($"InputServiceFactory::CreateTsf3Processor：{YesNo(report.HasInputServiceFactory)}");
        sb.AppendLine($"GipFactory::CreateTsf3Processor：{YesNo(report.HasGipFactory)}");
        sb.AppendLine($"TSF3inWin32：{YesNo(report.HasTsf3InWin32)}");
        if (report.Win10Family)
        {
            sb.AppendLine("Windows 10 21H2 系列：注册可以成功，但系统默认只放行微软输入法。");
            sb.AppendLine("本项目通过 hook IsTsf3ProfileSupported、DoesActive 和 CreateTsf3Processor 放行本输入法。");
            if (server)
                sb.AppendLine("当前是服务器版本，同样走 21H2 的 TSF3 闸门。");
        }
        else
        {
            sb.AppendLine("Windows 11：同样注册 TSF3 / DualMode / LocalServer，并注入同一套 ctfmon hook。");
        }
        return new Tsf3Diagnostics
        {
            Build = report.Build,
            ServerSku = report.ServerSku,
            InputServicePresent = report.InputServicePresent,
            HasDoesSupportTsf3 = report.HasDoesSupportTsf3,
            HasInputServiceFactory = report.HasInputServiceFactory,
            HasGipFactory = report.HasGipFactory,
            HasTsf3InWin32 = report.HasTsf3InWin32,
            InputServiceVersion = report.InputServiceVersion,
            Summary = sb.ToString(),
        };
    }

    static string YesNo(bool value) => value ? "yes" : "no";

    static int IndexOf(byte[] haystack, byte[] needle)
    {
        for (int i = 0; i <= haystack.Length - needle.Length; i++)
        {
            int j = 0;
            for (; j < needle.Length; j++)
            {
                if (haystack[i + j] != needle[j])
                    break;
            }
            if (j == needle.Length)
                return i;
        }
        return -1;
    }

    static bool IsServerSku()
    {
        try
        {
            using var key = Registry.LocalMachine.OpenSubKey(@"SOFTWARE\Microsoft\Windows NT\CurrentVersion");
            var product = key?.GetValue("ProductName") as string ?? "";
            var installation = key?.GetValue("InstallationType") as string ?? "";
            return installation.Contains("Server", StringComparison.OrdinalIgnoreCase)
                || product.Contains("Server", StringComparison.OrdinalIgnoreCase);
        }
        catch
        {
            return false;
        }
    }

    static bool PdbFileContains(string pdbName, string needle)
    {
        var candidates = new[]
        {
            Path.Combine(Path.GetTempPath(), "WeaselFluentSymbols", pdbName),
            Path.Combine(@"C:\agent\symbols", pdbName),
            Path.Combine(@"C:\agent\symtest", pdbName),
        };
        foreach (var path in candidates)
        {
            if (!File.Exists(path))
                continue;
            var bytes = File.ReadAllBytes(path);
            var text = System.Text.Encoding.ASCII.GetString(bytes);
            if (text.Contains(needle, StringComparison.Ordinal))
                return true;
        }
        return false;
    }

    static (bool DoesSupport, bool InputServiceFactory, bool GipFactory, bool Tsf3InWin32) ProbePdb(string imagePath)
    {
        var probe = Path.Combine(AppContext.BaseDirectory, "WeaselFluent.Probe.exe");
        if (!File.Exists(probe) || !File.Exists(imagePath))
            return default;
        try
        {
            var psi = new ProcessStartInfo(probe)
            {
                RedirectStandardOutput = true,
                UseShellExecute = false,
                CreateNoWindow = true,
            };
            using var process = Process.Start(psi);
            if (process == null)
                return default;
            var output = process.StandardOutput.ReadToEnd();
            process.WaitForExit(15000);
            return (
                output.Contains("DoesActiveInputProfileSupportTSF3: yes"),
                output.Contains("InputServiceFactory::CreateTsf3Processor: yes"),
                output.Contains("GipFactory::CreateTsf3Processor: yes"),
                output.Contains("Feature_TSF3inWin32 hint: yes"));
        }
        catch
        {
            return default;
        }
    }
}
