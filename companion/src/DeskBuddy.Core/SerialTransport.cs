using System.IO.Ports;
using System.Runtime.CompilerServices;
using System.Text;
using System.Threading.Channels;

namespace DeskBuddy.Core;

/// <summary>
/// USB link: JSON lines at 921600 baud. Binary frames (art, icons, OTA) travel as base64 chunks,
/// <c>{"t":"bin","off":N,"len":M,"d":"..."}</c>, each acknowledged by <c>{"t":"bin_ok","off":N}</c>
/// before the next one goes, so the board's 4 KB receive buffer never overflows.
/// </summary>
public sealed class SerialTransport : ITransport
{
    public const int Baud = 921600;
    /// <summary>Raw bytes per chunk: 2732 base64 characters, well inside the board's 4096-byte line limit.</summary>
    public const int ChunkBytes = 2048;
    const int Tries = 3;
    const string Kick = "{\"t\":\"hello\",\"v\":1}\n";
    const string AckPrefix = "{\"t\":\"bin_ok\",\"off\":";

    readonly SerialPort? _port;
    Stream? _stream;
    readonly TimeSpan _ackTimeout, _helloTimeout;
    readonly SemaphoreSlim _write = new(1, 1);
    readonly CancellationTokenSource _stop = new();
    readonly Channel<string> _lines = Channel.CreateUnbounded<string>();
    readonly TaskCompletionSource _hello = new(TaskCreationOptions.RunContinuationsAsynchronously);
    readonly object _gate = new();
    TaskCompletionSource<long>? _ack;

    public SerialTransport(string portName)
    {
        // DTR/RTS stay low: on the CYD they drive EN/IO0, and raising them resets the board.
        _port = new SerialPort(portName, Baud) { DtrEnable = false, RtsEnable = false };
        _ackTimeout = TimeSpan.FromSeconds(2);
        _helloTimeout = TimeSpan.FromSeconds(12);
    }

    /// <summary>Over an already open stream (tests).</summary>
    public SerialTransport(Stream stream, TimeSpan ackTimeout, TimeSpan helloTimeout)
    {
        _stream = stream;
        _ackTimeout = ackTimeout;
        _helloTimeout = helloTimeout;
    }

    public bool SupportsBinary => true;

    /// <summary>Opens the port and waits for the board's hello; throws IOException when it doesn't come.</summary>
    public async Task ConnectAsync(CancellationToken ct)
    {
        if (_port is not null)
        {
            _port.Open();
            _stream = _port.BaseStream;
        }
        _ = Task.Run(ReadLoopAsync);
        // The board starts a USB session on the first JSON line it reads, and answers with its hello.
        // Opening the port can reset the board (seen on Linux), and a Wi-Fi session that is still
        // closing makes it answer "busy", so repeat the kick each second until the hello arrives.
        _ = Task.Run(async () =>
        {
            for (int i = 0; i < 12 && !_hello.Task.IsCompleted && !_stop.IsCancellationRequested; i++)
            {
                try { await WriteLineAsync(Kick).ConfigureAwait(false); await Task.WhenAny(_hello.Task, Task.Delay(1000, _stop.Token)).ConfigureAwait(false); }
                catch (Exception) { return; }
            }
        });
        try { await _hello.Task.WaitAsync(_helloTimeout, ct).ConfigureAwait(false); }
        catch (TimeoutException) { throw new IOException("Desk Buddy didn't answer over USB"); }
    }

    async Task ReadLoopAsync()
    {
        Exception? error = null;
        try
        {
            using var reader = new StreamReader(_stream!, Encoding.UTF8, false, 4096, leaveOpen: true);
            while (!_stop.IsCancellationRequested)
            {
                var line = await reader.ReadLineAsync(_stop.Token).ConfigureAwait(false);
                if (line is null) break;
                line = line.Trim();
                if (!line.StartsWith('{')) continue;  // firmware log output shares the port
                if (!_hello.Task.IsCompleted)
                {
                    if (!line.StartsWith("{\"t\":\"hello\"")) continue;  // e.g. "busy" from a closing Wi-Fi session
                    _hello.TrySetResult();
                }
                if (line.StartsWith(AckPrefix))
                {
                    if (long.TryParse(line[AckPrefix.Length..].TrimEnd('}'), out var off)) lock (_gate) _ack?.TrySetResult(off);
                    continue;
                }
                if (line.StartsWith("{\"t\":\"error\""))
                    lock (_gate) _ack?.TrySetException(new IOException("Desk Buddy rejected a frame: " + line));
                _lines.Writer.TryWrite(line);
            }
        }
        catch (Exception e) { error = e; }
        var lost = new IOException("USB link closed", error);
        lock (_gate) _ack?.TrySetException(lost);
        _hello.TrySetException(lost);
        _lines.Writer.TryComplete(error is OperationCanceledException ? null : error);
    }

    async Task WriteLineAsync(string line)
    {
        var bytes = Encoding.UTF8.GetBytes(line);
        await _write.WaitAsync().ConfigureAwait(false);
        try
        {
            await _stream!.WriteAsync(bytes).ConfigureAwait(false);
            await _stream.FlushAsync().ConfigureAwait(false);
        }
        finally { _write.Release(); }
    }

    public Task SendTextAsync(string json) => WriteLineAsync(json + "\n");

    public async Task SendBinaryAsync(byte[] frame)
    {
        for (int off = 0; off < frame.Length; off += ChunkBytes)
        {
            var n = Math.Min(ChunkBytes, frame.Length - off);
            var line = $"{{\"t\":\"bin\",\"off\":{off},\"len\":{frame.Length},\"d\":\"{Convert.ToBase64String(frame, off, n)}\"}}\n";
            await SendChunkAsync(line, off + n).ConfigureAwait(false);
        }
    }

    /// <summary>Sends one chunk and waits for its ack, resending on silence (the board re-acks a repeat without storing it twice).</summary>
    async Task SendChunkAsync(string line, long expect)
    {
        for (int attempt = 0; attempt < Tries; attempt++)
        {
            var ack = new TaskCompletionSource<long>(TaskCreationOptions.RunContinuationsAsynchronously);
            lock (_gate) _ack = ack;
            try
            {
                await WriteLineAsync(line).ConfigureAwait(false);
                long got;
                try { got = await ack.Task.WaitAsync(_ackTimeout).ConfigureAwait(false); }
                catch (TimeoutException) { continue; }
                if (got != expect) throw new IOException($"Desk Buddy acked byte {got}, expected {expect}");
                return;
            }
            finally { lock (_gate) if (_ack == ack) _ack = null; }
        }
        throw new IOException("Desk Buddy stopped acknowledging data over USB");
    }

    public async IAsyncEnumerable<TransportMessage> ReadAsync([EnumeratorCancellation] CancellationToken ct)
    {
        await foreach (var line in _lines.Reader.ReadAllAsync(ct).ConfigureAwait(false))
            yield return new TransportMessage(line, null);
    }

    public ValueTask DisposeAsync()
    {
        _stop.Cancel();
        try { _port?.Close(); } catch (Exception) { }
        _port?.Dispose();
        if (_port is null) _stream?.Dispose();
        return ValueTask.CompletedTask;
    }
}
