using System.Runtime.InteropServices;
using System.Text;

namespace WeaselFluent.Shared;

public static class Protocol
{
    public const uint Magic = 0x55465757; // "WWFU"
    public const ushort Major = 1;
    public const ushort Minor = 0;
    public const int MaxTextChars = 128;
    public const int PipeTimeoutMs = 250;
    public const string PipeName = @"\\.\pipe\WeaselFluent.WinUI.v1";

    public static string SessionPipeName()
    {
        var session = System.Diagnostics.Process.GetCurrentProcess().SessionId;
        return PipeName + ".Session" + session;
    }
}

public enum IpcCommand : uint
{
    Ping = 1,
    KeyEvent = 2,
    FocusChanged = 3,
    Activate = 4,
    Deactivate = 5,
    SelectCandidate = 6,
    QueryState = 7,
    SetAsciiMode = 8,
    CommitText = 9,
    EndSession = 10,
    SetUiIntegrated = 11,
}

public enum EditAction : uint
{
    None = 0,
    Rewrite = 1,
    Commit = 2,
    Cancel = 3,
}

[Flags]
public enum RequestFlags : uint
{
    None = 0,
    KeyDown = 1,
    Focused = 2,
    AnchorValid = 4,
    IntegratedUi = 8,
    Preview = 16,
}

[Flags]
public enum ResponseFlags : uint
{
    None = 0,
    Handled = 1,
    Composing = 2,
    AsciiMode = 4,
    TextValid = 8,
}

[StructLayout(LayoutKind.Sequential, Pack = 1, CharSet = CharSet.Unicode)]
public struct MessageHeader
{
    public uint Magic;
    public ushort Major;
    public ushort Minor;
    public ushort HeaderSize;
    public ushort Reserved;
    public uint TotalSize;
    public uint Command;
    public uint Flags;
    public ulong RequestId;
}

[StructLayout(LayoutKind.Sequential, Pack = 1, CharSet = CharSet.Unicode)]
public struct KeyRequest
{
    public MessageHeader Header;
    public uint StructSize;
    public uint VirtualKey;
    public uint Flags;
    public int AnchorLeft;
    public int AnchorTop;
    public int AnchorRight;
    public int AnchorBottom;
    public ulong SessionId;
    public uint CandidateIndex;
    public uint TextLength;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = Protocol.MaxTextChars)]
    public string Text;
}

[StructLayout(LayoutKind.Sequential, Pack = 1, CharSet = CharSet.Unicode)]
public struct KeyResponse
{
    public MessageHeader Header;
    public uint StructSize;
    public int OperationResult;
    public uint Action;
    public uint Flags;
    public uint HighlightedIndex;
    public uint CandidateCount;
    public uint TextLength;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = Protocol.MaxTextChars)]
    public string Text;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = Protocol.MaxTextChars)]
    public string Preedit;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = Protocol.MaxTextChars)]
    public string Candidates;
}

public static class ProtocolIo
{
    public static byte[] Serialize<T>(T value) where T : struct
    {
        var size = Marshal.SizeOf<T>();
        var buffer = new byte[size];
        var ptr = Marshal.AllocHGlobal(size);
        try
        {
            Marshal.StructureToPtr(value, ptr, false);
            Marshal.Copy(ptr, buffer, 0, size);
            return buffer;
        }
        finally
        {
            Marshal.FreeHGlobal(ptr);
        }
    }

    public static T Deserialize<T>(byte[] buffer) where T : struct
    {
        var size = Marshal.SizeOf<T>();
        if (buffer.Length < size)
            throw new InvalidOperationException("IPC payload is truncated.");
        var ptr = Marshal.AllocHGlobal(size);
        try
        {
            Marshal.Copy(buffer, 0, ptr, size);
            return Marshal.PtrToStructure<T>(ptr);
        }
        finally
        {
            Marshal.FreeHGlobal(ptr);
        }
    }

    public static MessageHeader NewHeader(IpcCommand command, int totalSize, ulong requestId)
    {
        return new MessageHeader
        {
            Magic = Protocol.Magic,
            Major = Protocol.Major,
            Minor = Protocol.Minor,
            HeaderSize = (ushort)Marshal.SizeOf<MessageHeader>(),
            TotalSize = (uint)totalSize,
            Command = (uint)command,
            RequestId = requestId,
        };
    }

    public static bool IsValid(MessageHeader header)
    {
        return header.Magic == Protocol.Magic
            && header.Major == Protocol.Major
            && header.HeaderSize >= Marshal.SizeOf<MessageHeader>()
            && header.TotalSize >= header.HeaderSize;
    }

    public static string Clip(string? text)
    {
        if (string.IsNullOrEmpty(text))
            return string.Empty;
        return text.Length <= Protocol.MaxTextChars - 1
            ? text
            : text[..(Protocol.MaxTextChars - 1)];
    }
}
