using System.Net.WebSockets;
using System.Runtime.CompilerServices;
using System.Text;

namespace DeskBuddy.Core;

/// <summary>Wi-Fi link: the board's WebSocket at ws://host:81/ws.</summary>
public sealed class WsTransport : ITransport
{
    readonly Uri _uri;
    readonly ClientWebSocket _ws = new();

    public WsTransport(string host, int port = Discovery.CompanionPort) => _uri = new Uri($"ws://{host}:{port}/ws");

    public bool SupportsBinary => true;

    public async Task ConnectAsync(CancellationToken ct)
    {
        _ws.Options.KeepAliveInterval = TimeSpan.FromSeconds(10);
        using var timeout = CancellationTokenSource.CreateLinkedTokenSource(ct);
        timeout.CancelAfter(TimeSpan.FromSeconds(5));
        await _ws.ConnectAsync(_uri, timeout.Token).ConfigureAwait(false);
    }

    public Task SendTextAsync(string json) =>
        _ws.SendAsync(Encoding.UTF8.GetBytes(json), WebSocketMessageType.Text, true, CancellationToken.None);

    public Task SendBinaryAsync(byte[] frame) =>
        _ws.SendAsync(frame, WebSocketMessageType.Binary, true, CancellationToken.None);

    public async IAsyncEnumerable<TransportMessage> ReadAsync([EnumeratorCancellation] CancellationToken ct)
    {
        var buf = new byte[8192];
        using var msg = new MemoryStream();
        while (_ws.State == WebSocketState.Open)
        {
            var r = await _ws.ReceiveAsync(buf, ct).ConfigureAwait(false);
            if (r.MessageType == WebSocketMessageType.Close) yield break;
            msg.Write(buf, 0, r.Count);
            if (!r.EndOfMessage) continue;
            var bytes = msg.ToArray();
            msg.SetLength(0);
            yield return r.MessageType == WebSocketMessageType.Text
                ? new TransportMessage(Encoding.UTF8.GetString(bytes), null)
                : new TransportMessage(null, bytes);
        }
    }

    public async ValueTask DisposeAsync()
    {
        try
        {
            if (_ws.State == WebSocketState.Open)
            {
                using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(1));
                await _ws.CloseAsync(WebSocketCloseStatus.NormalClosure, null, cts.Token).ConfigureAwait(false);
            }
        }
        catch (Exception) { }
        _ws.Dispose();
    }
}
