using Microsoft.UI.Xaml;
using WeaselFluent.Core;

namespace WeaselFluent.Host;

public partial class App : Application
{
    public static AppConfig Config { get; private set; } = AppConfig.Load();
    public static InputSession? Session { get; private set; }
    public static CandidateWindow? Candidates { get; private set; }
    public static SettingsWindow? Settings { get; private set; }
    static PipeServer? _pipe;

    readonly bool _embedding;

    public App(bool embedding = false)
    {
        _embedding = embedding;
        InitializeComponent();
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        var cmd = Environment.GetCommandLineArgs();
        if (cmd.Any(a => a.Equals("--verify", StringComparison.OrdinalIgnoreCase)))
        {
            var code = Verify.Run();
            Environment.Exit(code);
            return;
        }

        Session = new InputSession(Config, AppContext.BaseDirectory);
        Session.StateChanged += state =>
        {
            var window = Candidates;
            window?.DispatcherQueue.TryEnqueue(() => window.Apply(state));
        };
        _pipe = new PipeServer(Session);
        _pipe.Start();
        try
        {
            HookInjector.InjectTip3(Path.Combine(AppContext.BaseDirectory, WeaselFluent.Shared.Ids.Tip3DllName));
        }
        catch (Exception ex)
        {
            File.WriteAllText(Path.Combine(Path.GetTempPath(), "WeaselFluentHook.txt"), ex.ToString());
        }
        try
        {
            LocalServer.Start();
        }
        catch (Exception ex)
        {
            File.WriteAllText(Path.Combine(Path.GetTempPath(), "WeaselFluentHost.crash.txt"), ex.ToString());
            if (_embedding)
                throw;
        }

        try
        {
            Candidates = new CandidateWindow();
        }
        catch (Exception ex)
        {
            File.WriteAllText(Path.Combine(Path.GetTempPath(), "WeaselFluentHost.crash.txt"), ex.ToString());
        }
        if (cmd.Any(a => a.Equals("--demo", StringComparison.OrdinalIgnoreCase)))
        {
            Candidates?.Apply(new CandidateState
            {
                IsComposing = true,
                Preedit = "nihao",
                Candidates =
                {
                    new CandidateItem { Index = 0, Text = "你好" },
                    new CandidateItem { Index = 1, Text = "拟好" },
                    new CandidateItem { Index = 2, Text = "泥壕" },
                    new CandidateItem { Index = 3, Text = "你" },
                    new CandidateItem { Index = 4, Text = "呢" },
                    new CandidateItem { Index = 5, Text = "尼" },
                    new CandidateItem { Index = 6, Text = "拟" },
                },
                IsLastPage = false,
                AnchorLeft = 280,
                AnchorTop = 320,
                AnchorBottom = 340,
            });
        }

        if (cmd.Any(a => a.Equals("--settings", StringComparison.OrdinalIgnoreCase) || a.Equals("-s", StringComparison.OrdinalIgnoreCase))
            || cmd.Length <= 1)
        {
            try
            {
                Settings = new SettingsWindow();
                Settings.Activate();
            }
            catch (Exception ex)
            {
                File.WriteAllText(Path.Combine(Path.GetTempPath(), "WeaselFluentHost.crash.txt"), ex.ToString());
                throw;
            }
        }
    }
}
