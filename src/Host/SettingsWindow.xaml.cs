using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using WeaselFluent.Core;
using WinRT.Interop;

namespace WeaselFluent.Host;

public sealed partial class SettingsWindow : Window
{
    public SettingsWindow()
    {
        InitializeComponent();
        Title = "小狼毫 WinUI 设置";
        var hwnd = WindowNative.GetWindowHandle(this);
        var appWindow = AppWindow.GetFromWindowId(Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwnd));
        appWindow.Resize(new Windows.Graphics.SizeInt32(980, 680));
        try
        {
            SystemBackdrop = new MicaBackdrop();
        }
        catch
        {
            // Windows 10 falls back to the default solid backdrop.
        }
        Nav.SelectedItem = Nav.MenuItems[0];
        ShowAppearance();
    }

    void Nav_SelectionChanged(NavigationView sender, NavigationViewSelectionChangedEventArgs args)
    {
        var tag = (args.SelectedItem as NavigationViewItem)?.Tag as string;
        ContentPanel.Children.Clear();
        switch (tag)
        {
            case "layout": ShowLayout(); break;
            case "tsf3": ShowTsf3(); break;
            case "about": ShowAbout(); break;
            default: ShowAppearance(); break;
        }
    }

    void ShowAppearance()
    {
        AddHeader("个性化与排版", "候选窗使用 WinUI 3 Fluent 材质、系统强调色和微软雅黑 UI。");
        AddPreviewCard();

        var theme = new ComboBox { Width = 220, HorizontalAlignment = HorizontalAlignment.Right };
        theme.Items.Add("跟随系统");
        theme.Items.Add("浅色");
        theme.Items.Add("深色");
        theme.SelectedIndex = App.Config.ThemeMode switch { "light" => 1, "dark" => 2, _ => 0 };
        theme.SelectionChanged += (_, _) =>
        {
            App.Config.ThemeMode = theme.SelectedIndex switch { 1 => "light", 2 => "dark", _ => "system" };
            App.Config.Save();
        };
        ContentPanel.Children.Add(Card("主题", "跟随系统、浅色或深色。", theme));

        var font = new NumberBox
        {
            Value = App.Config.FontSize,
            Minimum = 12,
            Maximum = 28,
            Width = 140,
            SpinButtonPlacementMode = NumberBoxSpinButtonPlacementMode.Compact,
        };
        font.ValueChanged += (_, _) => { App.Config.FontSize = (int)font.Value; App.Config.Save(); };
        ContentPanel.Children.Add(Card("候选词字号", "候选文字大小，界面自动使用微软雅黑 UI。", font));
    }

    void ShowLayout()
    {
        AddHeader("输入与按键", "控制候选排列、每页数量和预编辑显示。");
        var orientation = new ComboBox { Width = 220 };
        orientation.Items.Add("水平排列");
        orientation.Items.Add("垂直排列");
        orientation.SelectedIndex = App.Config.Orientation == "vertical" ? 1 : 0;
        orientation.SelectionChanged += (_, _) =>
        {
            App.Config.Orientation = orientation.SelectedIndex == 1 ? "vertical" : "horizontal";
            App.Config.Save();
        };
        ContentPanel.Children.Add(Card("候选窗排列方向", "水平适合单行胶囊，垂直适合逐条浏览。", orientation));

        var page = new Slider { Minimum = 3, Maximum = 9, StepFrequency = 1, Value = App.Config.PageSize, Width = 220 };
        page.ValueChanged += (_, _) => { App.Config.PageSize = (int)page.Value; App.Config.Save(); };
        ContentPanel.Children.Add(Card("每页候选词数量", "推荐 5 个，范围 3 到 9。", page));

        var preedit = new ToggleSwitch { IsOn = App.Config.ShowPreedit, OnContent = "开", OffContent = "关" };
        preedit.Toggled += (_, _) => { App.Config.ShowPreedit = preedit.IsOn; App.Config.Save(); };
        ContentPanel.Children.Add(Card("显示预编辑拼音", "在候选条上方显示当前拼音。", preedit));
    }

    void ShowTsf3()
    {
        AddHeader("TSF3 与系统", "Windows 10 与 Windows 11 都注册 TSF3 / DualMode / LocalServer，并通过 ctfmon hook 接入。");
        var report = Tsf3Diagnostics.Collect();
        var registration = TsfRegistration.Verify();
        ContentPanel.Children.Add(InfoCard("当前系统探测", report.Summary.Trim()));
        ContentPanel.Children.Add(InfoCard("注册状态", registration));

        var register = new Button { Content = "注册输入法", Style = (Style)Application.Current.Resources["AccentButtonStyle"] };
        register.Click += (_, _) =>
        {
            try
            {
                var baseDir = AppContext.BaseDirectory;
                TsfRegistration.Register(Path.Combine(baseDir, "WeaselFluent.Host.exe"), Path.Combine(baseDir, WeaselFluent.Shared.Ids.TipDllName));
                HookInjector.InjectTip3(Path.Combine(baseDir, WeaselFluent.Shared.Ids.Tip3DllName));
                ContentPanel.Children.Add(new TextBlock { Text = "已注册并注入 TSF3 hook。", Margin = new Thickness(4, 0, 0, 0) });
            }
            catch (Exception ex)
            {
                ContentPanel.Children.Add(new TextBlock { Text = ex.Message, TextWrapping = TextWrapping.Wrap });
            }
        };
        ContentPanel.Children.Add(Card("注册到系统输入法列表", "写入 TSF profile、TSF3/DualMode 类别，并加入中文输入法。", register));

        var inject = new Button { Content = "重新注入 hook" };
        inject.Click += (_, _) =>
        {
            try
            {
                HookInjector.InjectTip3(Path.Combine(AppContext.BaseDirectory, WeaselFluent.Shared.Ids.Tip3DllName));
            }
            catch (Exception ex)
            {
                ContentPanel.Children.Add(new TextBlock { Text = ex.Message, TextWrapping = TextWrapping.Wrap });
            }
        };
        ContentPanel.Children.Add(Card("ctfmon TSF3 hook", "向当前会话的 ctfmon 注入 Tip3，放行本输入法进入 TSF3。", inject));
    }

    void ShowAbout()
    {
        AddHeader("关于", "小狼毫 WinUI");
        ContentPanel.Children.Add(Card(
            "小狼毫 WinUI",
            "C# + WinUI 3 前端，词典 / Rime 后端。TSF3 在 Windows 10 与 Windows 11 上都通过注册 DualMode/LocalServer/TSF3，并 hook InputService 与 msctf 接入。",
            null));
    }

    void AddHeader(string title, string subtitle)
    {
        ContentPanel.Children.Add(new TextBlock
        {
            Text = title,
            FontSize = 28,
            FontFamily = (FontFamily)Application.Current.Resources["ImeFont"],
            Margin = new Thickness(0, 4, 0, 0),
        });
        ContentPanel.Children.Add(new TextBlock
        {
            Text = subtitle,
            Opacity = 0.7,
            TextWrapping = TextWrapping.Wrap,
            Margin = new Thickness(0, 0, 0, 8),
        });
    }

    void AddPreviewCard()
    {
        var chips = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8 };
        chips.Children.Add(PreviewChip("1  你好", true));
        chips.Children.Add(PreviewChip("2  拟好", false));
        chips.Children.Add(PreviewChip("3  泥壕", false));
        var previewBody = new StackPanel { Spacing = 2 };
        previewBody.Children.Add(new TextBlock { Text = "nihao", Opacity = 0.7, Foreground = new SolidColorBrush(Microsoft.UI.Colors.White), FontSize = 12 });
        previewBody.Children.Add(chips);
        var preview = new Border
        {
            CornerRadius = new CornerRadius(8),
            Padding = new Thickness(12, 8, 12, 8),
            Background = new SolidColorBrush(Windows.UI.Color.FromArgb(255, 44, 44, 44)),
            HorizontalAlignment = HorizontalAlignment.Left,
            Child = previewBody,
        };
        ContentPanel.Children.Add(preview);
    }

    static Border PreviewChip(string text, bool active)
    {
        return new Border
        {
            CornerRadius = new CornerRadius(6),
            Padding = new Thickness(8, 3, 8, 3),
            Background = active
                ? (Brush)Application.Current.Resources["ImeAccentBrush"]
                : new SolidColorBrush(Microsoft.UI.Colors.Transparent),
            Child = new TextBlock
            {
                Text = text,
                Foreground = new SolidColorBrush(Microsoft.UI.Colors.White),
                FontFamily = (FontFamily)Application.Current.Resources["ImeFont"],
            },
        };
    }

    static Border InfoCard(string title, string body)
    {
        var panel = new StackPanel { Spacing = 8 };
        panel.Children.Add(new TextBlock { Text = title, FontSize = 14 });
        panel.Children.Add(new TextBlock
        {
            Text = body,
            Opacity = 0.75,
            TextWrapping = TextWrapping.Wrap,
            FontSize = 12,
            FontFamily = new FontFamily("Consolas"),
        });
        return new Border
        {
            CornerRadius = new CornerRadius(8),
            Padding = new Thickness(16, 14, 16, 14),
            Background = (Brush)Application.Current.Resources["CardBackgroundFillColorDefaultBrush"],
            BorderBrush = (Brush)Application.Current.Resources["CardStrokeColorDefaultBrush"],
            BorderThickness = new Thickness(1),
            Child = panel,
        };
    }

    static Border Card(string title, string subtitle, UIElement? control)
    {
        var text = new StackPanel { Spacing = 2, VerticalAlignment = VerticalAlignment.Center };
        text.Children.Add(new TextBlock { Text = title, FontSize = 14 });
        text.Children.Add(new TextBlock { Text = subtitle, Opacity = 0.65, TextWrapping = TextWrapping.Wrap, FontSize = 12 });

        var grid = new Grid { ColumnSpacing = 16 };
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        grid.Children.Add(text);
        if (control != null)
        {
            if (control is FrameworkElement fe)
            {
                Grid.SetColumn(fe, 1);
                fe.VerticalAlignment = VerticalAlignment.Center;
            }
            grid.Children.Add(control);
        }

        return new Border
        {
            CornerRadius = new CornerRadius(8),
            Padding = new Thickness(16, 14, 16, 14),
            Background = (Brush)Application.Current.Resources["CardBackgroundFillColorDefaultBrush"],
            BorderBrush = (Brush)Application.Current.Resources["CardStrokeColorDefaultBrush"],
            BorderThickness = new Thickness(1),
            Child = grid,
        };
    }
}
