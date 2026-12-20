using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using WeaselFluent.Core;

namespace WeaselFluent.Host;

public sealed partial class SettingsWindow : Window
{
    public SettingsWindow()
    {
        InitializeComponent();
        Title = "小狼毫 WinUI 设置";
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
        ContentPanel.Children.Add(new TextBlock { Text = "外观", FontSize = 24 });
        var theme = new ComboBox { Header = "主题", Width = 240 };
        theme.Items.Add("system");
        theme.Items.Add("light");
        theme.Items.Add("dark");
        theme.SelectedItem = App.Config.ThemeMode;
        theme.SelectionChanged += (_, _) => { App.Config.ThemeMode = theme.SelectedItem?.ToString() ?? "system"; App.Config.Save(); };
        ContentPanel.Children.Add(theme);

        var font = new NumberBox { Header = "候选字号", Value = App.Config.FontSize, Minimum = 12, Maximum = 28, Width = 240 };
        font.ValueChanged += (_, _) => { App.Config.FontSize = (int)font.Value; App.Config.Save(); };
        ContentPanel.Children.Add(font);
    }

    void ShowLayout()
    {
        ContentPanel.Children.Add(new TextBlock { Text = "排版", FontSize = 24 });
        var orientation = new ComboBox { Header = "候选排列", Width = 240 };
        orientation.Items.Add("horizontal");
        orientation.Items.Add("vertical");
        orientation.SelectedItem = App.Config.Orientation;
        orientation.SelectionChanged += (_, _) => { App.Config.Orientation = orientation.SelectedItem?.ToString() ?? "horizontal"; App.Config.Save(); };
        ContentPanel.Children.Add(orientation);

        var page = new NumberBox { Header = "每页候选数", Value = App.Config.PageSize, Minimum = 3, Maximum = 9, Width = 240 };
        page.ValueChanged += (_, _) => { App.Config.PageSize = (int)page.Value; App.Config.Save(); };
        ContentPanel.Children.Add(page);
    }

    void ShowTsf3()
    {
        ContentPanel.Children.Add(new TextBlock { Text = "TSF3", FontSize = 24 });
        var report = Tsf3Diagnostics.Collect();
        ContentPanel.Children.Add(new TextBlock { Text = report.Summary, TextWrapping = TextWrapping.Wrap });
        var inject = new Button { Content = "重新注入 ctfmon TSF3 hook" };
        inject.Click += (_, _) =>
        {
            try
            {
                HookInjector.InjectTip3(Path.Combine(AppContext.BaseDirectory, WeaselFluent.Shared.Ids.Tip3DllName));
            }
            catch (Exception ex)
            {
                ContentPanel.Children.Add(new TextBlock { Text = ex.Message });
            }
        };
        ContentPanel.Children.Add(inject);
    }

    void ShowAbout()
    {
        ContentPanel.Children.Add(new TextBlock { Text = "关于", FontSize = 24 });
        ContentPanel.Children.Add(new TextBlock
        {
            Text = "小狼毫 WinUI：C# + WinUI 3 前端，Rime/词典后端，TSF3 通过 hook InputService/msctf 接入。界面已从 Qt 迁到 WinUI 3。",
            TextWrapping = TextWrapping.Wrap,
        });
    }
}
