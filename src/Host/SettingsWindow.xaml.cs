using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using WeaselFluent.Core;
using WinRT.Interop;

namespace WeaselFluent.Host;

public sealed partial class SettingsWindow : Window
{
    static readonly (string Tag, string Title, string Glyph)[] Pages =
    {
        ("general", "常规", "\uE713"),
        ("shortcuts", "快捷键", "\uE765"),
        ("appearance", "外观", "\uE771"),
        ("dictionary", "词库", "\uE82D"),
        ("advanced", "高级", "\uE90F"),
        ("about", "关于", "\uE946"),
    };

    static readonly (string Name, string Hex)[] HighlightChoices =
    {
        ("跟随主题", ""),
        ("蓝色", "#0078D4"),
        ("紫色", "#8764B8"),
        ("粉色", "#E3008C"),
        ("橙色", "#CA5010"),
        ("棕色", "#8E562E"),
        ("绿色", "#107C10"),
    };

    string _page = "general";

    public SettingsWindow()
    {
        InitializeComponent();
        Title = "小狼毫设置";
        var hwnd = WindowNative.GetWindowHandle(this);
        var appWindow = AppWindow.GetFromWindowId(Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwnd));
        appWindow.Resize(new Windows.Graphics.SizeInt32(980, 680));
        try
        {
            SystemBackdrop = new MicaBackdrop();
        }
        catch
        {
            // Windows 10 falls back to the solid page background.
        }
        BuildNav();
        ShowPage("general");
    }

    void BuildNav()
    {
        NavPanel.Children.Clear();
        foreach (var page in Pages)
        {
            var selected = page.Tag == _page;
            var row = new Grid { Height = 36 };
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(3) });
            row.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            var accent = new Border
            {
                Width = 3,
                Height = 16,
                CornerRadius = new CornerRadius(2),
                Background = selected
                    ? (Brush)Application.Current.Resources["ImeAccentBrush"]
                    : new SolidColorBrush(Microsoft.UI.Colors.Transparent),
                VerticalAlignment = VerticalAlignment.Center,
            };
            var content = new StackPanel
            {
                Orientation = Orientation.Horizontal,
                Spacing = 12,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(10, 0, 8, 0),
            };
            content.Children.Add(new FontIcon
            {
                Glyph = page.Glyph,
                FontFamily = new FontFamily("Segoe MDL2 Assets"),
                FontSize = 16,
            });
            content.Children.Add(new TextBlock
            {
                Text = page.Title,
                FontFamily = (FontFamily)Application.Current.Resources["ImeFont"],
                FontSize = 14,
                VerticalAlignment = VerticalAlignment.Center,
            });
            Grid.SetColumn(content, 1);
            row.Children.Add(accent);
            row.Children.Add(content);

            var button = new Button
            {
                Content = row,
                HorizontalAlignment = HorizontalAlignment.Stretch,
                HorizontalContentAlignment = HorizontalAlignment.Stretch,
                Padding = new Thickness(4, 0, 4, 0),
                CornerRadius = new CornerRadius(4),
                BorderThickness = new Thickness(selected ? 1 : 0),
                BorderBrush = new SolidColorBrush(Windows.UI.Color.FromArgb(255, 210, 210, 210)),
                Background = selected
                    ? new SolidColorBrush(Windows.UI.Color.FromArgb(255, 255, 255, 255))
                    : new SolidColorBrush(Microsoft.UI.Colors.Transparent),
                Tag = page.Tag,
            };
            button.Click += (_, _) => ShowPage((string)button.Tag);
            NavPanel.Children.Add(button);
        }
    }

    void ShowPage(string tag)
    {
        _page = tag;
        BuildNav();
        ContentPanel.Children.Clear();
        switch (tag)
        {
            case "shortcuts": ShowShortcuts(); break;
            case "appearance": ShowAppearance(); break;
            case "dictionary": ShowDictionary(); break;
            case "advanced": ShowAdvanced(); break;
            case "about": ShowAbout(); break;
            default: ShowGeneral(); break;
        }
    }

    void ShowGeneral()
    {
        AddTitle("常规");
        AddSection("输入");
        AddToggle("显示预编辑拼音", "在候选栏上方显示当前拼音。正文里已经显示拼音时可以关掉。", App.Config.ShowPreedit, on =>
        {
            App.Config.ShowPreedit = on;
            SaveAndRefresh();
        });
        AddToggle("显示候选序号", "在候选词前显示 1 到 9 的序号。", App.Config.ShowLabel, on =>
        {
            App.Config.ShowLabel = on;
            SaveAndRefresh();
        });

        var orientation = new ComboBox { Width = 160 };
        orientation.Items.Add("横向");
        orientation.Items.Add("纵向");
        orientation.SelectedIndex = App.Config.Orientation == "vertical" ? 1 : 0;
        orientation.SelectionChanged += (_, _) =>
        {
            App.Config.Orientation = orientation.SelectedIndex == 1 ? "vertical" : "horizontal";
            SaveAndRefresh();
        };
        AddSetting("候选排列", "横向是新版中文输入法的候选栏，纵向按条列出。", orientation);

        AddSection("默认");
        var schema = new ComboBox { Width = 180 };
        schema.Items.Add("朙月拼音");
        schema.SelectedIndex = 0;
        AddSetting("输入方案", "当前使用拼音方案。", schema);
    }

    void ShowShortcuts()
    {
        AddTitle("快捷键");
        AddSection("模式切换");
        AddInfo("中英文切换", "Shift");
        AddInfo("候选翻页", "Page Up / Page Down，或候选栏右侧的翻页按钮");
        AddSection("选词");
        AddInfo("选择候选", "数字键 1 到 9，空格确认当前高亮候选");
        AddInfo("移动高亮", "方向键，或减号 / 等号");
        AddInfo("取消输入", "Esc");
    }

    void ShowAppearance()
    {
        AddTitle("外观");
        ContentPanel.Children.Add(BuildPreview());

        AddSection("候选栏");
        var page = new ComboBox { Width = 120 };
        for (int i = 3; i <= 9; i++)
            page.Items.Add(i.ToString());
        page.SelectedIndex = Math.Clamp(App.Config.PageSize, 3, 9) - 3;
        page.SelectionChanged += (_, _) =>
        {
            App.Config.PageSize = page.SelectedIndex + 3;
            App.Session?.ApplyConfig();
            SaveAndRefresh();
        };
        AddSetting("每页候选词数量", null, page);

        var font = new ComboBox { Width = 180 };
        font.Items.Add("微软雅黑 UI");
        font.SelectedIndex = 0;
        AddSetting("候选字体", null, font);

        var size = new ComboBox { Width = 120 };
        size.Items.Add("小");
        size.Items.Add("中");
        size.Items.Add("大");
        size.Items.Add("特大");
        size.SelectedIndex = App.Config.FontSize switch { <= 14 => 0, <= 16 => 1, <= 20 => 2, _ => 3 };
        size.SelectionChanged += (_, _) =>
        {
            App.Config.FontSize = size.SelectedIndex switch { 0 => 14, 2 => 18, 3 => 22, _ => 16 };
            SaveAndRefresh();
        };
        AddSetting("候选字号", null, size);

        AddSection("输入法主题");
        var theme = new ComboBox { Width = 160 };
        theme.Items.Add("跟随系统");
        theme.Items.Add("浅色");
        theme.Items.Add("深色");
        theme.SelectedIndex = App.Config.ThemeMode switch { "light" => 1, "dark" => 2, _ => 0 };
        theme.SelectionChanged += (_, _) =>
        {
            App.Config.ThemeMode = theme.SelectedIndex switch { 1 => "light", 2 => "dark", _ => "system" };
            SaveAndRefresh();
            ShowPage("appearance");
        };
        AddSetting("主题模式", null, theme);

        var highlight = new ComboBox { Width = 160 };
        var selected = 0;
        for (int i = 0; i < HighlightChoices.Length; i++)
        {
            highlight.Items.Add(HighlightChoices[i].Name);
            if (string.Equals(App.Config.HighlightColor, HighlightChoices[i].Hex, StringComparison.OrdinalIgnoreCase))
                selected = i;
        }
        highlight.SelectedIndex = selected;
        highlight.SelectionChanged += (_, _) =>
        {
            if (highlight.SelectedIndex < 0)
                return;
            App.Config.HighlightColor = HighlightChoices[highlight.SelectedIndex].Hex;
            SaveAndRefresh();
            ShowPage("appearance");
        };
        AddSetting("高亮颜色", null, highlight);
        ContentPanel.Children.Add(BuildColorRow());
    }

    void ShowDictionary()
    {
        AddTitle("词库");
        AddSection("候选排序");
        AddInfo("当前后端", App.Config.Backend == "rime" ? "Rime" : "本地词典，找不到 Rime 时自动回退");
        AddSection("学习");
        AddInfo("方案", "luna_pinyin");
        AddInfo("用户目录", AppConfig.DirectoryPath);
    }

    void ShowAdvanced()
    {
        AddTitle("高级");
        AddSection("TSF3 与系统");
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
                ShowPage("advanced");
            }
            catch (Exception ex)
            {
                ContentPanel.Children.Add(new TextBlock { Text = ex.Message, TextWrapping = TextWrapping.Wrap });
            }
        };
        AddSetting("注册到系统输入法列表", "写入 TSF profile、TSF3/DualMode 类别，并加入中文输入法。", register);

        var inject = new Button { Content = "重新注入" };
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
        AddSetting("ctfmon TSF3 hook", "向当前会话的 ctfmon 注入 Tip3，放行本输入法进入 TSF3。", inject);
    }

    void ShowAbout()
    {
        AddTitle("关于");
        AddSection("关于本应用");
        var about = new StackPanel { Spacing = 4 };
        about.Children.Add(new TextBlock
        {
            Text = "小狼毫 WinUI",
            FontSize = 16,
            FontFamily = (FontFamily)Application.Current.Resources["ImeFont"],
        });
        about.Children.Add(new TextBlock
        {
            Text = "C# + WinUI 3 前端，词典 / Rime 后端。候选栏和设置页按新版中文输入法的布局排列。",
            Opacity = 0.7,
            TextWrapping = TextWrapping.Wrap,
            FontSize = 12,
        });
        ContentPanel.Children.Add(Card(about));
    }

    Border BuildPreview()
    {
        var dark = App.Config.ThemeMode == "dark" ||
            (App.Config.ThemeMode == "system" && Application.Current.RequestedTheme == ApplicationTheme.Dark);
        var face = dark ? Windows.UI.Color.FromArgb(255, 36, 36, 36) : Windows.UI.Color.FromArgb(255, 255, 255, 255);
        var text = dark ? Windows.UI.Color.FromArgb(255, 222, 222, 222) : Windows.UI.Color.FromArgb(255, 36, 36, 36);
        var index = dark ? Windows.UI.Color.FromArgb(255, 177, 177, 177) : Windows.UI.Color.FromArgb(255, 112, 112, 112);
        var highlight = CandidateWindow.TryParseColor(App.Config.HighlightColor, out var custom)
            ? custom
            : (dark ? Windows.UI.Color.FromArgb(255, 255, 255, 255) : Windows.UI.Color.FromArgb(255, 36, 36, 36));
        var highlightText = (0.2126 * highlight.R + 0.7152 * highlight.G + 0.0722 * highlight.B) / 255.0 > 0.62
            ? Windows.UI.Color.FromArgb(255, 36, 36, 36)
            : Windows.UI.Color.FromArgb(255, 255, 255, 255);

        var row = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 2, VerticalAlignment = VerticalAlignment.Center };
        string[] words = { "你", "呢", "尼", "拟", "泥", "妮", "逆" };
        for (int i = 0; i < words.Length; i++)
        {
            var selected = i == 0;
            var item = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 6 };
            item.Children.Add(new TextBlock
            {
                Text = (i + 1).ToString(),
                FontSize = App.Config.FontSize,
                Foreground = new SolidColorBrush(selected ? highlightText : index),
                FontFamily = (FontFamily)Application.Current.Resources["ImeFont"],
            });
            item.Children.Add(new TextBlock
            {
                Text = words[i],
                FontSize = App.Config.FontSize,
                Foreground = new SolidColorBrush(selected ? highlightText : text),
                FontFamily = (FontFamily)Application.Current.Resources["ImeFont"],
            });
            row.Children.Add(new Border
            {
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(12, 4, 12, 4),
                MinHeight = 30,
                Background = new SolidColorBrush(selected ? highlight : Microsoft.UI.Colors.Transparent),
                Child = item,
            });
        }
        row.Children.Add(PreviewIcon("\uE76B", text));
        row.Children.Add(PreviewIcon("\uE76C", text));
        row.Children.Add(PreviewIcon("\uE70D", text));

        return new Border
        {
            CornerRadius = new CornerRadius(12),
            Padding = new Thickness(4),
            Margin = new Thickness(0, 8, 0, 8),
            HorizontalAlignment = HorizontalAlignment.Center,
            Background = new SolidColorBrush(face),
            BorderBrush = new SolidColorBrush(dark ? Windows.UI.Color.FromArgb(255, 58, 58, 58) : Microsoft.UI.Colors.Transparent),
            BorderThickness = new Thickness(dark ? 1 : 0),
            Child = row,
        };
    }

    static FontIcon PreviewIcon(string glyph, Windows.UI.Color color) => new()
    {
        Glyph = glyph,
        FontFamily = new FontFamily("Segoe MDL2 Assets"),
        FontSize = 12,
        Margin = new Thickness(8, 0, 6, 0),
        Foreground = new SolidColorBrush(color),
        VerticalAlignment = VerticalAlignment.Center,
    };

    Border BuildColorRow()
    {
        var row = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 10, VerticalAlignment = VerticalAlignment.Center };
        foreach (var choice in HighlightChoices)
        {
            var fill = choice.Hex.Length == 0
                ? Windows.UI.Color.FromArgb(255, 36, 36, 36)
                : Parse(choice.Hex);
            var selected = string.Equals(App.Config.HighlightColor ?? "", choice.Hex, StringComparison.OrdinalIgnoreCase);
            var dot = new Button
            {
                Width = 28,
                Height = 28,
                Padding = new Thickness(0),
                CornerRadius = new CornerRadius(14),
                Background = new SolidColorBrush(fill),
                BorderThickness = new Thickness(selected ? 2 : 0),
                BorderBrush = new SolidColorBrush(Windows.UI.Color.FromArgb(255, 0, 120, 212)),
                Tag = choice.Hex,
            };
            ToolTipService.SetToolTip(dot, choice.Name);
            dot.Click += (_, _) =>
            {
                App.Config.HighlightColor = (string)dot.Tag;
                SaveAndRefresh();
                ShowPage("appearance");
            };
            row.Children.Add(dot);
        }

        var grid = new Grid { ColumnSpacing = 16 };
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        grid.Children.Add(new TextBlock
        {
            Text = "选择高亮颜色",
            VerticalAlignment = VerticalAlignment.Center,
            FontSize = 14,
        });
        Grid.SetColumn(row, 1);
        grid.Children.Add(row);
        return Card(grid);
    }

    void AddTitle(string title)
    {
        ContentPanel.Children.Add(new TextBlock
        {
            Text = title,
            FontSize = 28,
            FontWeight = Microsoft.UI.Text.FontWeights.SemiBold,
            FontFamily = (FontFamily)Application.Current.Resources["ImeFont"],
            Margin = new Thickness(0, 8, 0, 12),
        });
    }

    void AddSection(string title)
    {
        ContentPanel.Children.Add(new TextBlock
        {
            Text = title,
            FontSize = 14,
            FontWeight = Microsoft.UI.Text.FontWeights.SemiBold,
            FontFamily = (FontFamily)Application.Current.Resources["ImeFont"],
            Margin = new Thickness(0, 12, 0, 4),
        });
    }

    void AddSetting(string title, string? subtitle, UIElement control)
    {
        var text = new StackPanel { Spacing = 2, VerticalAlignment = VerticalAlignment.Center };
        text.Children.Add(new TextBlock { Text = title, FontSize = 14 });
        if (!string.IsNullOrEmpty(subtitle))
        {
            text.Children.Add(new TextBlock
            {
                Text = subtitle,
                Opacity = 0.65,
                TextWrapping = TextWrapping.Wrap,
                FontSize = 12,
            });
        }

        var grid = new Grid { ColumnSpacing = 16, MinWidth = 640 };
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        grid.Children.Add(text);
        if (control is FrameworkElement fe)
        {
            Grid.SetColumn(fe, 1);
            fe.VerticalAlignment = VerticalAlignment.Center;
        }
        grid.Children.Add(control);
        ContentPanel.Children.Add(Card(grid));
    }

    void AddToggle(string title, string subtitle, bool value, Action<bool> changed)
    {
        var state = new TextBlock
        {
            Text = value ? "开" : "关",
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(0, 0, 8, 0),
            FontSize = 14,
        };
        var toggle = new ToggleSwitch
        {
            IsOn = value,
            OnContent = "",
            OffContent = "",
            MinWidth = 0,
        };
        toggle.Toggled += (_, _) =>
        {
            state.Text = toggle.IsOn ? "开" : "关";
            changed(toggle.IsOn);
        };
        var row = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
        row.Children.Add(state);
        row.Children.Add(toggle);
        AddSetting(title, subtitle, row);
    }

    void AddInfo(string title, string value) => AddSetting(title, value, new TextBlock { Text = "" });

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
        return Card(panel);
    }

    static Border Card(UIElement child) => new()
    {
        CornerRadius = new CornerRadius(8),
        Padding = new Thickness(16, 12, 16, 12),
        Background = (Brush)Application.Current.Resources["SettingsCardBrush"],
        BorderBrush = (Brush)Application.Current.Resources["SettingsCardStrokeBrush"],
        BorderThickness = new Thickness(1),
        HorizontalAlignment = HorizontalAlignment.Stretch,
        Child = child,
    };

    void SaveAndRefresh()
    {
        App.Config.Save();
        App.Candidates?.Refresh();
    }

    static Windows.UI.Color Parse(string hex)
    {
        CandidateWindow.TryParseColor(hex, out var color);
        return color;
    }
}
