namespace WeaselFluent.Core;

public sealed class DictionaryEngine
{
    readonly Dictionary<string, List<string>> _entries = new(StringComparer.OrdinalIgnoreCase);
    string _raw = "";
    int _highlight;
    int _page;
    int _pageSize = 7;
    bool _ascii;

    public bool AsciiMode => _ascii;
    public bool IsComposing => _raw.Length > 0;

    public void SetPageSize(int pageSize) => _pageSize = Math.Clamp(pageSize, 3, 9);

    public void Load(string path)
    {
        _entries.Clear();
        if (!File.Exists(path))
            return;
        foreach (var line in File.ReadLines(path))
        {
            if (string.IsNullOrWhiteSpace(line) || line.StartsWith('#'))
                continue;
            var parts = line.Split('\t');
            if (parts.Length < 2)
                continue;
            var text = parts[0].Trim();
            var code = parts[1].Trim();
            if (text.Length == 0 || code.Length == 0)
                continue;
            if (!_entries.TryGetValue(code, out var list))
            {
                list = new List<string>();
                _entries[code] = list;
            }
            if (!list.Contains(text))
                list.Add(text);
        }
    }

    public CandidateState Snapshot()
    {
        var all = Lookup(_raw);
        var start = _page * _pageSize;
        var page = all.Skip(start).Take(_pageSize).Select((text, i) => new CandidateItem
        {
            Index = i,
            Text = text,
        }).ToList();
        return new CandidateState
        {
            IsComposing = IsComposing,
            AsciiMode = _ascii,
            Preedit = _raw,
            HighlightedIndex = Math.Clamp(_highlight, 0, Math.Max(0, page.Count - 1)),
            PageNo = _page,
            IsLastPage = start + _pageSize >= all.Count,
            Candidates = page,
        };
    }

    public CandidateState ProcessKey(uint vk, bool keyDown)
    {
        var state = Snapshot();
        state.CommitText = "";
        if (!keyDown)
        {
            if (vk == 0x10)
            {
                _ascii = !_ascii;
                Clear();
                return Snapshot();
            }
            return state;
        }

        if (_ascii)
            return Snapshot();

        if (vk >= 0x41 && vk <= 0x5A)
        {
            _raw += char.ToLowerInvariant((char)vk);
            _page = 0;
            _highlight = 0;
            return Snapshot();
        }

        if (!IsComposing)
            return Snapshot();

        switch (vk)
        {
            case 0x08:
                _raw = _raw[..^1];
                _page = 0;
                _highlight = 0;
                break;
            case 0x1B:
                Clear();
                break;
            case 0x20:
            case 0x0D:
                state = Snapshot();
                if (state.Candidates.Count > 0)
                    state.CommitText = state.Candidates[state.HighlightedIndex].Text;
                else
                    state.CommitText = _raw;
                Clear();
                state.IsComposing = false;
                state.Preedit = "";
                return state;
            case 0x25:
            case 0x26:
            case 0x21:
                MovePage(-1);
                break;
            case 0x22:
                MovePage(1);
                break;
            case 0xBD:
                MoveHighlight(-1);
                break;
            case 0x27:
            case 0x28:
            case 0xBB:
                MoveHighlight(1);
                break;
            default:
                if (vk >= 0x31 && vk <= 0x39)
                {
                    var index = (int)(vk - 0x31);
                    var current = Snapshot();
                    if (index < current.Candidates.Count)
                    {
                        current.CommitText = current.Candidates[index].Text;
                        Clear();
                        current.IsComposing = false;
                        current.Preedit = "";
                        return current;
                    }
                }
                break;
        }

        return Snapshot();
    }

    public CandidateState HighlightCandidate(int index)
    {
        var state = Snapshot();
        if (index >= 0 && index < state.Candidates.Count)
        {
            _highlight = index;
            return Snapshot();
        }
        return state;
    }

    public CandidateState ChangePage(int delta)
    {
        MovePage(delta);
        return Snapshot();
    }

    public CandidateState SelectCandidate(int index)
    {
        var state = Snapshot();
        if (index >= 0 && index < state.Candidates.Count)
        {
            state.CommitText = state.Candidates[index].Text;
            Clear();
            state.IsComposing = false;
            state.Preedit = "";
        }
        return state;
    }

    public void Clear()
    {
        _raw = "";
        _highlight = 0;
        _page = 0;
    }

    List<string> Lookup(string raw)
    {
        if (string.IsNullOrEmpty(raw))
            return new List<string>();
        if (_entries.TryGetValue(raw, out var exact))
            return exact;
        var prefix = _entries
            .Where(pair => pair.Key.StartsWith(raw, StringComparison.OrdinalIgnoreCase))
            .SelectMany(pair => pair.Value)
            .Distinct()
            .Take(40)
            .ToList();
        if (prefix.Count == 0)
            prefix.Add(raw);
        return prefix;
    }

    void MoveHighlight(int delta)
    {
        var all = Lookup(_raw);
        if (all.Count == 0)
            return;
        var absolute = _page * _pageSize + _highlight + delta;
        absolute = Math.Clamp(absolute, 0, all.Count - 1);
        _page = absolute / _pageSize;
        _highlight = absolute % _pageSize;
    }

    void MovePage(int delta)
    {
        var all = Lookup(_raw);
        if (all.Count == 0)
            return;
        var pages = (all.Count + _pageSize - 1) / _pageSize;
        _page = Math.Clamp(_page + delta, 0, Math.Max(0, pages - 1));
        _highlight = 0;
    }
}
