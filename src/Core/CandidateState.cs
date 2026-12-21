namespace WeaselFluent.Core;

public sealed class CandidateItem
{
    public int Index { get; set; }
    public string Text { get; set; } = "";
    public string Comment { get; set; } = "";
}

public sealed class CandidateState
{
    public bool IsComposing { get; set; }
    public bool AsciiMode { get; set; }
    public string Preedit { get; set; } = "";
    public string CommitText { get; set; } = "";
    public int HighlightedIndex { get; set; }
    public int PageNo { get; set; }
    public bool IsLastPage { get; set; } = true;
    public List<CandidateItem> Candidates { get; set; } = new();
    public int AnchorLeft { get; set; }
    public int AnchorTop { get; set; }
    public int AnchorRight { get; set; }
    public int AnchorBottom { get; set; }
    public bool IntegratedUi { get; set; }
}
