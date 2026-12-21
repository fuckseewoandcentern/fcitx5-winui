using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.Windows.ApplicationModel.DynamicDependency;
using WeaselFluent.Core;
using WeaselFluent.Shared;

namespace WeaselFluent.Host;

public static class Program
{
    [STAThread]
    static int Main(string[] args)
    {
        if (args.Any(a => a.Equals("--probe-tsf3", StringComparison.OrdinalIgnoreCase)))
        {
            Console.WriteLine(Tsf3Diagnostics.Collect().Summary);
            return 0;
        }

        if (args.Any(a => a.Equals("--register", StringComparison.OrdinalIgnoreCase)))
        {
            var baseDir = AppContext.BaseDirectory;
            TsfRegistration.Register(
                Path.Combine(baseDir, "WeaselFluent.Host.exe"),
                Path.Combine(baseDir, Ids.TipDllName));
            HookInjector.InjectTip3(Path.Combine(baseDir, Ids.Tip3DllName));
            Console.WriteLine("Registered TSF3 profile and injected ctfmon hooks.");
            return 0;
        }

        if (args.Any(a => a.Equals("--unregister", StringComparison.OrdinalIgnoreCase)))
        {
            TsfRegistration.Unregister(Path.Combine(AppContext.BaseDirectory, Ids.TipDllName));
            return 0;
        }

        if (args.Any(a => a.Equals("--inject-hooks", StringComparison.OrdinalIgnoreCase)))
        {
            HookInjector.InjectTip3(Path.Combine(AppContext.BaseDirectory, Ids.Tip3DllName));
            return 0;
        }

        if (args.Any(a => a.Equals("--verify-registration", StringComparison.OrdinalIgnoreCase)))
        {
            Console.WriteLine(TsfRegistration.Verify());
            return 0;
        }

        if (args.Any(a => a.Equals("--verify", StringComparison.OrdinalIgnoreCase)))
            return Verify.Run();

        var embedding = args.Any(a =>
            a.Equals("-Embedding", StringComparison.OrdinalIgnoreCase) ||
            a.Equals("/Embedding", StringComparison.OrdinalIgnoreCase));

        using var instance = new Mutex(true, @"Local\WeaselFluent.Host.Singleton", out var created);
        if (!created)
            return 0;

        Bootstrap.Initialize(0x00010006);
        WinRT.ComWrappersSupport.InitializeComWrappers();
        Application.Start(_ =>
        {
            var context = new DispatcherQueueSynchronizationContext(DispatcherQueue.GetForCurrentThread());
            SynchronizationContext.SetSynchronizationContext(context);
            new App(embedding);
        });
        return 0;
    }
}
