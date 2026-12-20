using System.Runtime.InteropServices;

namespace WeaselFluent.Core;

public sealed class RimeEngine : IDisposable
{
    IntPtr _lib;
    ulong _session;
    bool _loaded;

    delegate void SetupFn(ref RimeTraits traits);
    delegate void InitializeFn(ref RimeTraits traits);
    delegate int StartMaintenanceFn(int fullCheck);
    delegate void JoinMaintenanceFn();
    delegate ulong CreateSessionFn();
    delegate int DestroySessionFn(ulong session);
    delegate int ProcessKeyFn(ulong session, int keycode, int mask);
    delegate int GetContextFn(ulong session, ref RimeContext context);
    delegate int FreeContextFn(ref RimeContext context);
    delegate int GetCommitFn(ulong session, ref RimeCommit commit);
    delegate int FreeCommitFn(ref RimeCommit commit);
    delegate int SelectCandidateFn(ulong session, UIntPtr index);
    delegate void SetOptionFn(ulong session, [MarshalAs(UnmanagedType.LPUTF8Str)] string option, int value);

    SetupFn? _setup;
    InitializeFn? _initialize;
    StartMaintenanceFn? _startMaintenance;
    JoinMaintenanceFn? _joinMaintenance;
    CreateSessionFn? _createSession;
    DestroySessionFn? _destroySession;
    ProcessKeyFn? _processKey;
    GetContextFn? _getContext;
    FreeContextFn? _freeContext;
    GetCommitFn? _getCommit;
    FreeCommitFn? _freeCommit;
    SelectCandidateFn? _selectCandidate;
    SetOptionFn? _setOption;

    public bool IsLoaded => _loaded;

    public bool TryInitialize(string dllPath, string sharedDir, string userDir)
    {
        if (!File.Exists(dllPath))
            return false;
        _lib = NativeLibrary.Load(dllPath);
        _setup = Load<SetupFn>("RimeSetup");
        _initialize = Load<InitializeFn>("RimeInitialize");
        _startMaintenance = Load<StartMaintenanceFn>("RimeStartMaintenance");
        _joinMaintenance = Load<JoinMaintenanceFn>("RimeJoinMaintenanceThread");
        _createSession = Load<CreateSessionFn>("RimeCreateSession");
        _destroySession = Load<DestroySessionFn>("RimeDestroySession");
        _processKey = Load<ProcessKeyFn>("RimeProcessKey");
        _getContext = Load<GetContextFn>("RimeGetContext");
        _freeContext = Load<FreeContextFn>("RimeFreeContext");
        _getCommit = Load<GetCommitFn>("RimeGetCommit");
        _freeCommit = Load<FreeCommitFn>("RimeFreeCommit");
        _selectCandidate = Load<SelectCandidateFn>("RimeSelectCandidate") ?? Load<SelectCandidateFn>("RimeSelectCandidateOnCurrentPage");
        _setOption = Load<SetOptionFn>("RimeSetOption");
        if (_setup == null || _initialize == null || _createSession == null || _processKey == null)
            return false;

        Directory.CreateDirectory(userDir);
        var traits = new RimeTraits
        {
            data_size = Marshal.SizeOf<RimeTraits>() - sizeof(int),
            shared_data_dir = sharedDir,
            user_data_dir = userDir,
            distribution_name = "WeaselFluentWinUI",
            distribution_code_name = "weasel-fluent-winui",
            distribution_version = "1.0.0",
            app_name = "rime.weasel-fluent-winui",
            min_log_level = 2,
        };
        _setup(ref traits);
        _initialize(ref traits);
        if (_startMaintenance != null && _startMaintenance(0) != 0)
            _joinMaintenance?.Invoke();
        _session = _createSession();
        _loaded = _session != 0;
        return _loaded;
    }

    public CandidateState ProcessKey(uint vk, bool keyDown)
    {
        if (!_loaded || _processKey == null)
            return new CandidateState();
        int keycode = MapKey(vk);
        int mask = keyDown ? 0 : (1 << 30);
        _processKey(_session, keycode, mask);
        return ReadState();
    }

    public CandidateState SelectCandidate(int index)
    {
        _selectCandidate?.Invoke(_session, (UIntPtr)index);
        return ReadState();
    }

    public void SetAscii(bool ascii) => _setOption?.Invoke(_session, "ascii_mode", ascii ? 1 : 0);

    CandidateState ReadState()
    {
        var state = new CandidateState();
        if (_getCommit != null && _freeCommit != null)
        {
            var commit = new RimeCommit { data_size = Marshal.SizeOf<RimeCommit>() - sizeof(int) };
            if (_getCommit(_session, ref commit) != 0)
            {
                state.CommitText = Marshal.PtrToStringUTF8(commit.text) ?? "";
                _freeCommit(ref commit);
            }
        }
        if (_getContext == null || _freeContext == null)
            return state;
        var context = new RimeContext { data_size = Marshal.SizeOf<RimeContext>() - sizeof(int) };
        if (_getContext(_session, ref context) != 0)
        {
            state.Preedit = Marshal.PtrToStringUTF8(context.composition.preedit) ?? "";
            state.IsComposing = !string.IsNullOrEmpty(state.Preedit);
            state.HighlightedIndex = context.menu.highlighted_candidate_index;
            state.PageNo = context.menu.page_no;
            state.IsLastPage = context.menu.is_last_page != 0;
            int count = context.menu.num_candidates;
            int stride = Marshal.SizeOf<RimeCandidate>();
            for (int i = 0; i < count; i++)
            {
                var cand = Marshal.PtrToStructure<RimeCandidate>(context.menu.candidates + i * stride);
                state.Candidates.Add(new CandidateItem
                {
                    Index = i,
                    Text = Marshal.PtrToStringUTF8(cand.text) ?? "",
                    Comment = Marshal.PtrToStringUTF8(cand.comment) ?? "",
                });
            }
            _freeContext(ref context);
        }
        return state;
    }

    static int MapKey(uint vk) => vk switch
    {
        0x08 => 0xff08,
        0x09 => 0xff09,
        0x0D => 0xff0d,
        0x1B => 0xff1b,
        0x20 => 0x0020,
        0x25 => 0xff51,
        0x26 => 0xff52,
        0x27 => 0xff53,
        0x28 => 0xff54,
        0x21 => 0xff55,
        0x22 => 0xff56,
        0x10 => 0xffe1,
        _ => (int)vk,
    };

    T? Load<T>(string name) where T : Delegate
    {
        if (!NativeLibrary.TryGetExport(_lib, name, out var ptr) || ptr == IntPtr.Zero)
            return null;
        return Marshal.GetDelegateForFunctionPointer<T>(ptr);
    }

    public void Dispose()
    {
        if (_loaded && _session != 0)
            _destroySession?.Invoke(_session);
        if (_lib != IntPtr.Zero)
            NativeLibrary.Free(_lib);
        _loaded = false;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct RimeTraits
    {
        public int data_size;
        [MarshalAs(UnmanagedType.LPUTF8Str)] public string? shared_data_dir;
        [MarshalAs(UnmanagedType.LPUTF8Str)] public string? user_data_dir;
        [MarshalAs(UnmanagedType.LPUTF8Str)] public string? distribution_name;
        [MarshalAs(UnmanagedType.LPUTF8Str)] public string? distribution_code_name;
        [MarshalAs(UnmanagedType.LPUTF8Str)] public string? distribution_version;
        [MarshalAs(UnmanagedType.LPUTF8Str)] public string? app_name;
        public IntPtr modules;
        public int min_log_level;
        public IntPtr log_dir;
        public IntPtr prebuilt_data_dir;
        public IntPtr staging_dir;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct RimeComposition
    {
        public int length;
        public int cursor_pos;
        public int sel_start;
        public int sel_end;
        public IntPtr preedit;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct RimeCandidate
    {
        public IntPtr text;
        public IntPtr comment;
        public IntPtr reserved;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct RimeMenu
    {
        public int page_size;
        public int page_no;
        public int is_last_page;
        public int highlighted_candidate_index;
        public int num_candidates;
        public IntPtr candidates;
        public IntPtr select_keys;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct RimeContext
    {
        public int data_size;
        public RimeComposition composition;
        public RimeMenu menu;
        public IntPtr commit_text_preview;
        public IntPtr select_labels;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct RimeCommit
    {
        public int data_size;
        public IntPtr text;
    }
}
