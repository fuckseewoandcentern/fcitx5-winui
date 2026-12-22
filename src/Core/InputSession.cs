namespace WeaselFluent.Core;

public sealed class InputSession : IDisposable
{
    readonly DictionaryEngine _dict = new();
    readonly RimeEngine _rime = new();
    readonly AppConfig _config;
    bool _useRime;

    public event Action<CandidateState>? StateChanged;
    public CandidateState Current { get; private set; } = new();

    public InputSession(AppConfig config, string baseDir)
    {
        _config = config;
        _dict.SetPageSize(config.PageSize);
        var dictPath = Path.Combine(baseDir, "assets", "dict.txt");
        if (!File.Exists(dictPath))
            dictPath = Path.Combine(baseDir, "dict.txt");
        _dict.Load(dictPath);

        var rimeDll = Path.Combine(baseDir, "rime.dll");
        var shared = Path.Combine(baseDir, "rime-data");
        var user = Path.Combine(AppConfig.DirectoryPath, "rime");
        if ((config.Backend is "rime" or "auto") && File.Exists(rimeDll) && Directory.Exists(shared))
            _useRime = _rime.TryInitialize(rimeDll, shared, user);
    }

    public CandidateState ProcessKey(uint vk, bool keyDown, int left, int top, int right, int bottom)
    {
        CandidateState state = _useRime ? _rime.ProcessKey(vk, keyDown) : _dict.ProcessKey(vk, keyDown);
        state.AnchorLeft = left;
        state.AnchorTop = top;
        state.AnchorRight = right;
        state.AnchorBottom = bottom;
        Current = state;
        StateChanged?.Invoke(state);
        return state;
    }

    public CandidateState HighlightCandidate(int index)
    {
        CandidateState state = _useRime ? Current : _dict.HighlightCandidate(index);
        if (_useRime)
            state.HighlightedIndex = index;
        Current = state;
        StateChanged?.Invoke(state);
        return state;
    }

    public void ApplyConfig()
    {
        _dict.SetPageSize(_config.PageSize);
    }

    public CandidateState ChangePage(int delta)
    {
        CandidateState state;
        if (_useRime)
        {
            state = _rime.ProcessKey(delta > 0 ? 0x22u : 0x21u, true);
        }
        else
        {
            state = _dict.ChangePage(delta);
        }
        state.AnchorLeft = Current.AnchorLeft;
        state.AnchorTop = Current.AnchorTop;
        state.AnchorRight = Current.AnchorRight;
        state.AnchorBottom = Current.AnchorBottom;
        state.IntegratedUi = Current.IntegratedUi;
        Current = state;
        StateChanged?.Invoke(state);
        return state;
    }

    public void SetIntegratedUi(bool integrated)
    {
        Current.IntegratedUi = integrated;
        StateChanged?.Invoke(Current);
    }

    public CandidateState SelectCandidate(int index)
    {
        CandidateState state = _useRime ? _rime.SelectCandidate(index) : _dict.SelectCandidate(index);
        Current = state;
        StateChanged?.Invoke(state);
        return state;
    }

    public void Hide()
    {
        Current = new CandidateState { AsciiMode = Current.AsciiMode };
        StateChanged?.Invoke(Current);
    }

    public void Dispose() => _rime.Dispose();
}
