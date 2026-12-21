using System.IO.Pipes;
using System.Runtime.InteropServices;
using WeaselFluent.Shared;

namespace WeaselFluent.Core;

public sealed class PipeServer : IDisposable
{
    readonly InputSession _session;
    readonly CancellationTokenSource _cts = new();
    Task? _loop;

    public PipeServer(InputSession session) => _session = session;

    public void Start()
    {
        _loop = Task.Run(ListenAsync);
    }

    async Task ListenAsync()
    {
        var name = Protocol.SessionPipeName().Replace(@"\\.\pipe\", "");
        while (!_cts.IsCancellationRequested)
        {
            try
            {
                using var pipe = new NamedPipeServerStream(name, PipeDirection.InOut, 8, PipeTransmissionMode.Message, PipeOptions.Asynchronous);
                await pipe.WaitForConnectionAsync(_cts.Token);
                var buffer = new byte[Marshal.SizeOf<KeyRequest>()];
                var read = await pipe.ReadAsync(buffer, _cts.Token);
                if (read < Marshal.SizeOf<MessageHeader>())
                    continue;
                var request = ProtocolIo.Deserialize<KeyRequest>(buffer);
                var response = Handle(request);
                var payload = ProtocolIo.Serialize(response);
                await pipe.WriteAsync(payload, _cts.Token);
            }
            catch (OperationCanceledException)
            {
                break;
            }
            catch
            {
                await Task.Delay(20, _cts.Token);
            }
        }
    }

    KeyResponse Handle(KeyRequest request)
    {
        var response = new KeyResponse
        {
            Header = ProtocolIo.NewHeader((IpcCommand)request.Header.Command, Marshal.SizeOf<KeyResponse>(), request.Header.RequestId),
            StructSize = (uint)(Marshal.SizeOf<KeyResponse>() - Marshal.SizeOf<MessageHeader>()),
            Text = "",
            Preedit = "",
            Candidates = "",
        };

        if (!ProtocolIo.IsValid(request.Header))
        {
            response.OperationResult = unchecked((int)0x80004005);
            return response;
        }

        var command = (IpcCommand)request.Header.Command;
        CandidateState state;
        switch (command)
        {
            case IpcCommand.Ping:
                response.OperationResult = 0;
                return response;
            case IpcCommand.Activate:
            case IpcCommand.FocusChanged:
                if ((request.Flags & (uint)RequestFlags.Focused) == 0 && command == IpcCommand.FocusChanged)
                    _session.Hide();
                response.Flags = (uint)ResponseFlags.Handled;
                return response;
            case IpcCommand.Deactivate:
            case IpcCommand.EndSession:
                _session.Hide();
                return response;
            case IpcCommand.SelectCandidate:
                state = (request.Flags & (uint)RequestFlags.Preview) != 0
                    ? _session.HighlightCandidate((int)request.CandidateIndex)
                    : _session.SelectCandidate((int)request.CandidateIndex);
                break;
            case IpcCommand.SetUiIntegrated:
                _session.SetIntegratedUi((request.Flags & (uint)RequestFlags.IntegratedUi) != 0);
                state = _session.Current;
                break;
            default:
                var keyDown = (request.Flags & (uint)RequestFlags.KeyDown) != 0 || command == IpcCommand.KeyEvent && request.VirtualKey != 0x10;
                if (request.VirtualKey == 0x10)
                    keyDown = (request.Flags & (uint)RequestFlags.KeyDown) != 0;
                state = _session.ProcessKey(request.VirtualKey, keyDown || request.VirtualKey != 0x10, request.AnchorLeft, request.AnchorTop, request.AnchorRight, request.AnchorBottom);
                break;
        }

        response.HighlightedIndex = (uint)state.HighlightedIndex;
        response.CandidateCount = (uint)state.Candidates.Count;
        response.Preedit = ProtocolIo.Clip(state.Preedit);
        response.Candidates = ProtocolIo.Clip(string.Join("\n", state.Candidates.Select(c => c.Text)));
        if (!string.IsNullOrEmpty(state.CommitText))
        {
            response.Action = (uint)EditAction.Commit;
            response.Text = ProtocolIo.Clip(state.CommitText);
            response.TextLength = (uint)response.Text.Length;
            response.Flags |= (uint)ResponseFlags.TextValid | (uint)ResponseFlags.Handled;
        }
        else if (state.IsComposing)
        {
            response.Action = (uint)EditAction.Rewrite;
            response.Text = ProtocolIo.Clip(state.Preedit);
            response.Flags |= (uint)ResponseFlags.Composing | (uint)ResponseFlags.Handled;
        }
        if (state.AsciiMode)
            response.Flags |= (uint)ResponseFlags.AsciiMode;
        if (state.IsComposing || !string.IsNullOrEmpty(state.CommitText) || request.VirtualKey is >= 0x41 and <= 0x5A)
            response.Flags |= (uint)ResponseFlags.Handled;
        return response;
    }

    public void Dispose()
    {
        _cts.Cancel();
        _cts.Dispose();
    }
}
