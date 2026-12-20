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

    public App()
    {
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
                },
                AnchorLeft = 400,
                AnchorBottom = 400,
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
