using System.Runtime.InteropServices;
using WeaselFluent.Shared;

namespace WeaselFluent.Host;

static class LocalServer
{
    static IntPtr _module;
    static Thread? _thread;
    static readonly ManualResetEventSlim _ready = new(false);
    static Exception? _error;

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr LoadLibrary(string path);

    [DllImport("kernel32.dll", CharSet = CharSet.Ansi, ExactSpelling = true)]
    static extern IntPtr GetProcAddress(IntPtr module, string name);

    [DllImport("ole32.dll")]
    static extern int CoInitializeEx(IntPtr reserved, uint coInit);

    [DllImport("user32.dll")]
    static extern int GetMessage(out Msg msg, IntPtr hwnd, uint min, uint max);

    [DllImport("user32.dll")]
    static extern bool TranslateMessage(ref Msg msg);

    [DllImport("user32.dll")]
    static extern IntPtr DispatchMessage(ref Msg msg);

    [StructLayout(LayoutKind.Sequential)]
    struct Msg
    {
        public IntPtr hwnd;
        public uint message;
        public IntPtr wParam;
        public IntPtr lParam;
        public uint time;
        public int x;
        public int y;
    }

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    delegate int LocalServerFn();

    public static void Start()
    {
        if (_thread != null)
            return;

        _thread = new Thread(Run)
        {
            IsBackground = true,
            Name = "WeaselLocalServer",
        };
        _thread.SetApartmentState(ApartmentState.STA);
        _thread.Start();
        if (!_ready.Wait(TimeSpan.FromSeconds(5)))
            throw new TimeoutException("LocalServer thread did not start");
        if (_error != null)
            throw _error;
    }

    static void Run()
    {
        try
        {
            CoInitializeEx(IntPtr.Zero, 0x2); // COINIT_APARTMENTTHREADED
            var tip = Path.Combine(AppContext.BaseDirectory, Ids.TipDllName);
            _module = LoadLibrary(tip);
            if (_module == IntPtr.Zero)
                throw new InvalidOperationException("LoadLibrary TIP failed: " + Marshal.GetLastWin32Error());

            var proc = GetProcAddress(_module, "StartWeaselLocalServer");
            if (proc == IntPtr.Zero)
                throw new InvalidOperationException("StartWeaselLocalServer missing");

            var start = Marshal.GetDelegateForFunctionPointer<LocalServerFn>(proc);
            var hr = start();
            if (hr < 0)
                throw new InvalidOperationException("StartWeaselLocalServer failed: 0x" + hr.ToString("X8"));
        }
        catch (Exception ex)
        {
            _error = ex;
            _ready.Set();
            return;
        }

        _ready.Set();
        while (GetMessage(out var msg, IntPtr.Zero, 0, 0) > 0)
        {
            TranslateMessage(ref msg);
            DispatchMessage(ref msg);
        }
    }
}
