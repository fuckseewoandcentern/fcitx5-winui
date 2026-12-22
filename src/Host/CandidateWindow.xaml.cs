using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using System.Runtime.InteropServices;
using WeaselFluent.Core;
using WinRT.Interop;

namespace WeaselFluent.Host;

public sealed partial class CandidateWindow : Window
{
    const int GwlExStyle = -20;
    const int WsExNoActivate = 0x08000000;
    const int WsExToolWindow = 0x00000080;
    const int WsExTopmost = 0x00000008;

    [DllImport("user32.dll")]
    static extern int GetWindowLong(IntPtr hWnd, int nIndex);

    [DllImport("user32.dll")]
    static extern int SetWindowLong(IntPtr hWnd, int nIndex, int dwNewLong);

    [DllImport("user32.dll")]
    static extern bool SetWindowPos(IntPtr hWnd, IntPtr insertAfter, int x, int y, int cx, int cy, uint flags);

    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);

    [DllImport("gdi32.dll")]
    static extern IntPtr CreateRoundRectRgn(int left, int top, int right, int bottom, int widthEllipse, int heightEllipse);

    [DllImport("user32.dll")]
    static extern int SetWindowRgn(IntPtr hWnd, IntPtr hRgn, bool redraw);

    bool _expanded;
    CandidateState? _last;

    public CandidateWindow()
    {
        InitializeComponent();
        var hwnd = WindowNative.GetWindowHandle(this);
        var ex = GetWindowLong(hwnd, GwlExStyle);
        SetWindowLong(hwnd, GwlExStyle, ex | WsExNoActivate | WsExToolWindow | WsExTopmost);
        var id = Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwnd);
        var appWindow = AppWindow.GetFromWindowId(id);
        appWindow.IsShownInSwitchers = false;
        ExtendsContentIntoTitleBar = true;
        if (appWindow.Presenter is OverlappedPresenter presenter)
        {
            presenter.IsResizable = false;
            presenter.IsMaximizable = false;
            presenter.IsMinimizable = false;
            presenter.SetBorderAndTitleBar(false, false);
        }

        int corner = 2;
        DwmSetWindowAttribute(hwnd, 33, ref corner, sizeof(int));
        int ncPolicy = 1; // DWMNCRP_DISABLED
        DwmSetWindowAttribute(hwnd, 2, ref ncPolicy, sizeof(int));
        int borderNone = unchecked((int)0xFFFFFFFE); // DWMWA_COLOR_NONE
        DwmSetWindowAttribute(hwnd, 34, ref borderNone, sizeof(int));
        appWindow.Hide();
    }

    public void Refresh()
    {
        if (_last != null)
            Apply(_last);
    }

    public void Apply(CandidateState state)
    {
        _last = state;
        if (state.IntegratedUi || !state.IsComposing || state.Candidates.Count == 0)
        {
            _expanded = false;
            var hwndHide = WindowNative.GetWindowHandle(this);
            AppWindow.GetFromWindowId(Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwndHide)).Hide();
            return;
        }

        var dark = IsDark();
        var face = dark ? Color(36, 36, 36) : Color(255, 255, 255);
        var frame = dark ? Color(58, 58, 58) : Color(0, 0, 0, 0);
        var text = dark ? Color(222, 222, 222) : Color(36, 36, 36);
        var index = dark ? Color(177, 177, 177) : Color(112, 112, 112);
        Chrome.Background = new SolidColorBrush(face);
        Chrome.BorderBrush = new SolidColorBrush(frame);
        Chrome.BorderThickness = new Thickness(dark ? 1 : 0);

        PreeditText.Foreground = new SolidColorBrush(text);
        PreeditText.Text = App.Config.ShowPreedit ? state.Preedit : "";
        PreeditText.Visibility = string.IsNullOrEmpty(PreeditText.Text) ? Visibility.Collapsed : Visibility.Visible;

        CandidatePanel.Children.Clear();
        var vertical = _expanded || App.Config.Orientation == "vertical";
        CandidatePanel.Orientation = vertical ? Orientation.Vertical : Orientation.Horizontal;
        var font = (FontFamily)Application.Current.Resources["ImeFont"];
        var highlight = HighlightFill(dark);
        var highlightText = Contrast(highlight);
        for (int i = 0; i < state.Candidates.Count; i++)
        {
            var item = state.Candidates[i];
            var row = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 6, VerticalAlignment = VerticalAlignment.Center };
            var indexText = new TextBlock
            {
                Text = App.Config.ShowLabel ? (i + 1).ToString() : "",
                FontFamily = font,
                FontSize = App.Config.FontSize,
                VerticalAlignment = VerticalAlignment.Center,
            };
            var textBlock = new TextBlock
            {
                Text = item.Text,
                FontFamily = font,
                FontSize = App.Config.FontSize,
                VerticalAlignment = VerticalAlignment.Center,
            };
            if (!string.IsNullOrEmpty(item.Comment))
            {
                row.Children.Add(indexText);
                row.Children.Add(textBlock);
                row.Children.Add(new TextBlock
                {
                    Text = item.Comment,
                    FontFamily = font,
                    FontSize = Math.Max(10, App.Config.FontSize - 6),
                    Opacity = 0.7,
                    VerticalAlignment = VerticalAlignment.Center,
                });
            }
            else
            {
                row.Children.Add(indexText);
                row.Children.Add(textBlock);
            }

            var selected = i == state.HighlightedIndex;
            var pill = new Border
            {
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(12, 4, 12, 4),
                MinHeight = 30,
                MinWidth = 32,
                Child = row,
                Background = selected ? new SolidColorBrush(highlight) : new SolidColorBrush(Microsoft.UI.Colors.Transparent),
            };
            indexText.Foreground = new SolidColorBrush(selected ? highlightText : index);
            textBlock.Foreground = new SolidColorBrush(selected ? highlightText : text);
            CandidatePanel.Children.Add(pill);
        }

        BuildActions(state, dark, text);
        if (vertical)
        {
            Grid.SetRow(CandidatePanel, 0);
            Grid.SetColumn(CandidatePanel, 0);
            Grid.SetColumnSpan(CandidatePanel, 2);
            Grid.SetRow(ActionPanel, 1);
            Grid.SetColumn(ActionPanel, 0);
            Grid.SetColumnSpan(ActionPanel, 2);
        }
        else
        {
            Grid.SetRow(CandidatePanel, 0);
            Grid.SetColumn(CandidatePanel, 0);
            Grid.SetColumnSpan(CandidatePanel, 1);
            Grid.SetRow(ActionPanel, 0);
            Grid.SetColumn(ActionPanel, 1);
            Grid.SetColumnSpan(ActionPanel, 1);
        }

        var hwnd = WindowNative.GetWindowHandle(this);
        var appWindow = AppWindow.GetFromWindowId(Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwnd));
        var x = state.AnchorLeft > 0 ? state.AnchorLeft : 80;
        var y = state.AnchorBottom > 0 ? state.AnchorBottom + 4 : 80;
        RootGrid.UpdateLayout();
        RootGrid.Measure(new Windows.Foundation.Size(980, 640));
        var width = Math.Max(vertical ? 240 : 280, (int)Math.Ceiling(RootGrid.DesiredSize.Width));
        var height = Math.Max(vertical ? 80 : 44, (int)Math.Ceiling(RootGrid.DesiredSize.Height));
        var work = DisplayArea.GetFromWindowId(Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwnd), DisplayAreaFallback.Primary).WorkArea;
        if (x + width > work.X + work.Width)
            x = Math.Max(work.X, work.X + work.Width - width);
        if (y + height > work.Y + work.Height)
            y = Math.Max(work.Y, (state.AnchorTop > 0 ? state.AnchorTop : y) - height - 4);
        appWindow.MoveAndResize(new Windows.Graphics.RectInt32(x, y, width, height));
        appWindow.Show();
        SetWindowPos(hwnd, new IntPtr(-1), x, y, width, height, 0x0010);
        var region = CreateRoundRectRgn(0, 0, width + 1, height + 1, 24, 24);
        if (region != IntPtr.Zero)
            SetWindowRgn(hwnd, region, true);
    }

    void BuildActions(CandidateState state, bool dark, Windows.UI.Color icon)
    {
        ActionPanel.Children.Clear();
        ActionPanel.Children.Add(IconButton("\uE76B", state.PageNo <= 0, dark, icon, () => App.Session?.ChangePage(-1)));
        ActionPanel.Children.Add(IconButton("\uE76C", state.IsLastPage, dark, icon, () => App.Session?.ChangePage(1)));
        ActionPanel.Children.Add(IconButton(_expanded ? "\uE70E" : "\uE70D", false, dark, icon, () =>
        {
            _expanded = !_expanded;
            if (_last != null)
                Apply(_last);
        }));
    }

    static Button IconButton(string glyph, bool disabled, bool dark, Windows.UI.Color icon, Action click)
    {
        var button = new Button
        {
            Width = 28,
            Height = 28,
            Padding = new Thickness(0),
            CornerRadius = new CornerRadius(8),
            Background = new SolidColorBrush(Microsoft.UI.Colors.Transparent),
            BorderThickness = new Thickness(0),
            IsEnabled = !disabled,
            Content = new FontIcon
            {
                Glyph = glyph,
                FontFamily = new FontFamily("Segoe MDL2 Assets"),
                FontSize = 12,
                Foreground = new SolidColorBrush(disabled ? (dark ? Color(119, 119, 119) : Color(0, 0, 0, 110)) : icon),
            },
        };
        button.Click += (_, _) => click();
        return button;
    }

    static bool IsDark() =>
        App.Config.ThemeMode == "dark" ||
        (App.Config.ThemeMode == "system" && Application.Current.RequestedTheme == ApplicationTheme.Dark);

    static Windows.UI.Color HighlightFill(bool dark)
    {
        if (TryParseColor(App.Config.HighlightColor, out var custom))
            return custom;
        return dark ? Color(255, 255, 255) : Color(36, 36, 36);
    }

    static Windows.UI.Color Contrast(Windows.UI.Color fill)
    {
        var luminance = (0.2126 * fill.R + 0.7152 * fill.G + 0.0722 * fill.B) / 255.0;
        return luminance > 0.62 ? Color(36, 36, 36) : Color(255, 255, 255);
    }

    public static bool TryParseColor(string? value, out Windows.UI.Color color)
    {
        color = Color(36, 36, 36);
        if (string.IsNullOrWhiteSpace(value))
            return false;
        var hex = value.Trim().TrimStart('#');
        if (hex.Length != 6)
            return false;
        try
        {
            color = Color(
                Convert.ToByte(hex[..2], 16),
                Convert.ToByte(hex[2..4], 16),
                Convert.ToByte(hex[4..6], 16));
            return true;
        }
        catch
        {
            return false;
        }
    }

    static Windows.UI.Color Color(byte r, byte g, byte b, byte a = 255) =>
        Windows.UI.Color.FromArgb(a, r, g, b);
}
