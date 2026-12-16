using System.IO.Ports;
using System.Runtime.CompilerServices;
using System.Text;

namespace DeskBuddy.Core;

/// <summary>USB link: JSON lines at 921600 baud. Carries no binary frames (no art, icons or OTA).</summary>
public sealed class SerialTransport : ITransport
{
    public const int Baud = 921600;
    readonly SerialPort _port;
    readonly CancellationTokenSource _kick = new();

    public SerialTransport(string portName)
    {
        // DTR/RTS stay low: on the CYD they drive EN/IO0, and raising them resets the board.
        _port = new SerialPort(portName, Baud) { DtrEnable = false, RtsEnable = false, NewLine = "\n", Encoding = Encoding.UTF8 };
    }

    public bool SupportsBinary => false;

    public Task ConnectAsync(CancellationToken ct)
    {
        _port.Open();
        // The board starts a USB session on the first JSON line it reads, and answers with its hello.
        // Opening the port can reset the board (seen on Linux), so the first line may land mid-boot:
        // repeat it each second until the board answers. A repeat after that is ignored by the board.
        _ = Task.Run(async () =>
        {
            for (int i = 0; i < 10 && !_kick.IsCancellationRequested; i++)
            {
                try { _port.Write(Kick); await Task.Delay(1000, _kick.Token); }
                catch (Exception) { return; }
            }
        });
        return Task.CompletedTask;
    }

    const string Kick = "{\"t\":\"hello\",\"v\":1}\n";

    public Task SendTextAsync(string json)
    {
        _port.Write(json + "\n");
        return Task.CompletedTask;
    }

    public Task SendBinaryAsync(byte[] frame) => throw new NotSupportedException("binary frames need Wi-Fi");

    public async IAsyncEnumerable<TransportMessage> ReadAsync([EnumeratorCancellation] CancellationToken ct)
    {
        using var reader = new StreamReader(_port.BaseStream, Encoding.UTF8, false, 4096, leaveOpen: true);
        while (!ct.IsCancellationRequested)
        {
            var line = await reader.ReadLineAsync(ct).ConfigureAwait(false);
            if (line is null) yield break;
            line = line.Trim();
            if (!line.StartsWith('{')) continue;  // the rest is firmware log output
            _kick.Cancel();
            yield return new TransportMessage(line, null);
        }
    }

    public ValueTask DisposeAsync()
    {
        _kick.Cancel();
        try { _port.Close(); } catch (Exception) { }
        _port.Dispose();
        return ValueTask.CompletedTask;
    }
}
