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

        int corner = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(hwnd, 33, ref corner, sizeof(int));
        appWindow.Hide();
    }

    public void Apply(CandidateState state)
    {
        if (state.IntegratedUi || !state.IsComposing || state.Candidates.Count == 0)
        {
            var hwndHide = WindowNative.GetWindowHandle(this);
            AppWindow.GetFromWindowId(Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwndHide)).Hide();
            return;
        }

        var dark = App.Config.ThemeMode == "dark" ||
            (App.Config.ThemeMode == "system" && Application.Current.RequestedTheme == ApplicationTheme.Dark);
        Chrome.Background = new SolidColorBrush(dark ? Windows.UI.Color.FromArgb(255, 44, 44, 44) : Windows.UI.Color.FromArgb(255, 249, 249, 249));
        Chrome.BorderBrush = new SolidColorBrush(dark ? Windows.UI.Color.FromArgb(40, 255, 255, 255) : Windows.UI.Color.FromArgb(28, 0, 0, 0));
        PreeditText.Foreground = new SolidColorBrush(dark ? Windows.UI.Color.FromArgb(255, 200, 200, 200) : Windows.UI.Color.FromArgb(255, 80, 80, 80));
        PreeditText.Text = App.Config.ShowPreedit ? state.Preedit : "";
        PreeditText.Visibility = string.IsNullOrEmpty(PreeditText.Text) ? Visibility.Collapsed : Visibility.Visible;

        CandidatePanel.Children.Clear();
        CandidatePanel.Orientation = App.Config.Orientation == "vertical" ? Orientation.Vertical : Orientation.Horizontal;
        var font = (FontFamily)Application.Current.Resources["ImeFont"];
        for (int i = 0; i < state.Candidates.Count; i++)
        {
            var item = state.Candidates[i];
            var row = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 4, VerticalAlignment = VerticalAlignment.Center };
            var index = new TextBlock
            {
                Text = App.Config.ShowLabel ? (i + 1).ToString() : "",
                FontFamily = font,
                FontSize = Math.Max(11, App.Config.FontSize - 2),
                Opacity = 0.55,
                VerticalAlignment = VerticalAlignment.Center,
            };
            var text = new TextBlock
            {
                Text = item.Text,
                FontFamily = font,
                FontSize = App.Config.FontSize,
                VerticalAlignment = VerticalAlignment.Center,
            };
            row.Children.Add(index);
            row.Children.Add(text);

            var pill = new Border
            {
                CornerRadius = new CornerRadius(6),
                Padding = new Thickness(8, 4, 10, 4),
                Child = row,
            };
            if (i == state.HighlightedIndex)
            {
                pill.Background = (Brush)Application.Current.Resources["ImeAccentBrush"];
                index.Foreground = new SolidColorBrush(Microsoft.UI.Colors.White);
                text.Foreground = new SolidColorBrush(Microsoft.UI.Colors.White);
                index.Opacity = 0.9;
            }
            else
            {
                pill.Background = new SolidColorBrush(Microsoft.UI.Colors.Transparent);
                text.Foreground = new SolidColorBrush(dark ? Microsoft.UI.Colors.White : Microsoft.UI.Colors.Black);
            }
            CandidatePanel.Children.Add(pill);
        }

        var hwnd = WindowNative.GetWindowHandle(this);
        var appWindow = AppWindow.GetFromWindowId(Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwnd));
        var x = state.AnchorLeft > 0 ? state.AnchorLeft : 80;
        var y = state.AnchorBottom > 0 ? state.AnchorBottom + 8 : 80;
        Chrome.Measure(new Windows.Foundation.Size(900, 420));
        var width = Math.Max(240, (int)Math.Ceiling(Chrome.DesiredSize.Width) + 8);
        var height = Math.Max(64, (int)Math.Ceiling(Chrome.DesiredSize.Height) + 8);
        if (App.Config.Orientation == "vertical")
            height = Math.Max(height, 44 + state.Candidates.Count * 32);
        appWindow.MoveAndResize(new Windows.Graphics.RectInt32(x, y, width, height));
        appWindow.Show();
        SetWindowPos(hwnd, new IntPtr(-1), x, y, width, height, 0x0010);
    }
}
