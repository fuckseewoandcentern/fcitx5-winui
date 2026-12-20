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
        appWindow.Hide();
    }

    public void Apply(CandidateState state)
    {
        if (!state.IsComposing || state.Candidates.Count == 0)
        {
            var hwndHide = WindowNative.GetWindowHandle(this);
            var idHide = Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwndHide);
            AppWindow.GetFromWindowId(idHide).Hide();
            return;
        }

        PreeditText.Text = App.Config.ShowPreedit ? state.Preedit : "";
        CandidatePanel.Children.Clear();
        CandidatePanel.Orientation = App.Config.Orientation == "vertical" ? Orientation.Vertical : Orientation.Horizontal;
        for (int i = 0; i < state.Candidates.Count; i++)
        {
            var item = state.Candidates[i];
            var label = App.Config.ShowLabel ? $"{i + 1}.{item.Text}" : item.Text;
            var block = new TextBlock
            {
                Text = label,
                FontSize = App.Config.FontSize,
                Margin = new Thickness(6, 2, 6, 2),
            };
            if (i == state.HighlightedIndex)
            {
                block.Foreground = new SolidColorBrush(Microsoft.UI.Colors.White);
                var pill = new Border
                {
                    Background = (Brush)Application.Current.Resources["AccentFillColorDefaultBrush"],
                    CornerRadius = new CornerRadius(App.Config.CornerRadius),
                    Child = block,
                    Padding = new Thickness(4, 2, 4, 2),
                };
                CandidatePanel.Children.Add(pill);
            }
            else
            {
                CandidatePanel.Children.Add(block);
            }
        }

        var hwnd = WindowNative.GetWindowHandle(this);
        var id = Microsoft.UI.Win32Interop.GetWindowIdFromWindow(hwnd);
        var appWindow = AppWindow.GetFromWindowId(id);
        var x = state.AnchorLeft > 0 ? state.AnchorLeft : 80;
        var y = state.AnchorBottom > 0 ? state.AnchorBottom + 8 : 80;
        RootPanel.Measure(new Windows.Foundation.Size(800, 400));
        var width = Math.Max(280, (int)Math.Ceiling(RootPanel.DesiredSize.Width) + 36);
        var height = Math.Max(88, (int)Math.Ceiling(RootPanel.DesiredSize.Height) + 28);
        if (App.Config.Orientation == "vertical")
            height = Math.Max(height, 48 + state.Candidates.Count * 28);
        appWindow.MoveAndResize(new Windows.Graphics.RectInt32(x, y, width, height));
        appWindow.Show();
        SetWindowPos(hwnd, new IntPtr(-1), x, y, width, height, 0x0010);
    }
}
