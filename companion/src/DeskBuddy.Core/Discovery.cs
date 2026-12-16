using System.Net;
using System.Net.Sockets;
using System.IO.Ports;

namespace DeskBuddy.Core;

public sealed record BoardEndpoint(string? Host, int Port, string? SerialPort)
{
    public ITransport CreateTransport() => Host is not null ? new WsTransport(Host, Port) : new SerialTransport(SerialPort!);
    public override string ToString() => Host is not null ? $"{Host}:{Port}" : SerialPort!;
}

/// <summary>
/// Finds the board: desk-buddy.local over Wi-Fi (Windows 10+ resolves .local itself), then the manual
/// address from settings, then a CH340 USB serial port.
/// </summary>
public static class Discovery
{
    public const string Hostname = "desk-buddy.local";
    public const int CompanionPort = 81;

    public static async Task<BoardEndpoint?> FindAsync(Config config, TimeSpan timeout, Func<string?>? serialFinder = null)
    {
        if (await ResolveAsync(Hostname, timeout).ConfigureAwait(false) is { } ip)
            return new BoardEndpoint(ip, CompanionPort, null);
        if (!string.IsNullOrWhiteSpace(config.ManualAddress))
        {
            var (host, port) = SplitHostPort(config.ManualAddress.Trim());
            return new BoardEndpoint(host, port, null);
        }
        var serial = (serialFinder ?? FindCh340Port)();
        return serial is null ? null : new BoardEndpoint(null, 0, serial);
    }

    public static (string Host, int Port) SplitHostPort(string address)
    {
        var i = address.LastIndexOf(':');
        if (i > 0 && address.IndexOf(':') == i && int.TryParse(address[(i + 1)..], out var p)) return (address[..i], p);
        return (address, CompanionPort);
    }

    static async Task<string?> ResolveAsync(string host, TimeSpan timeout)
    {
        try
        {
            using var cts = new CancellationTokenSource(timeout);
            var addrs = await Dns.GetHostAddressesAsync(host, AddressFamily.InterNetwork, cts.Token).ConfigureAwait(false);
            return addrs.FirstOrDefault()?.ToString();
        }
        catch (Exception) { return null; }
    }

    const string Ch340Vid = "1A86", Ch340Pid = "7523";

    /// <summary>The first present COM/tty port whose USB device is a CH340 (VID 1A86, PID 7523).</summary>
    public static string? FindCh340Port()
    {
        var present = SerialPort.GetPortNames();
        if (OperatingSystem.IsWindows()) return FindCh340Windows(present);
        if (OperatingSystem.IsLinux())
            return present.FirstOrDefault(p => IsCh340Linux(Path.GetFileName(p)));
        return null;
    }

    static bool IsCh340Linux(string tty)
    {
        // /sys/class/tty/ttyUSB0/device -> .../1-1:1.0/ttyUSB0 ; idVendor lives on the USB device two levels up.
        var dev = $"/sys/class/tty/{tty}/device";
        for (var dir = new DirectoryInfo(dev).ResolveLinkTarget(true) as DirectoryInfo; dir is not null; dir = dir.Parent)
        {
            var vid = Path.Combine(dir.FullName, "idVendor");
            if (File.Exists(vid))
                return File.ReadAllText(vid).Trim().Equals(Ch340Vid, StringComparison.OrdinalIgnoreCase)
                    && File.ReadAllText(Path.Combine(dir.FullName, "idProduct")).Trim().Equals(Ch340Pid, StringComparison.OrdinalIgnoreCase);
        }
        return false;
    }

    [System.Runtime.Versioning.SupportedOSPlatform("windows")]
    static string? FindCh340Windows(string[] present)
    {
        using var usb = Microsoft.Win32.Registry.LocalMachine.OpenSubKey($@"SYSTEM\CurrentControlSet\Enum\USB\VID_{Ch340Vid}&PID_{Ch340Pid}");
        if (usb is null) return null;
        foreach (var inst in usb.GetSubKeyNames())
        {
            using var p = usb.OpenSubKey($@"{inst}\Device Parameters");
            if (p?.GetValue("PortName") is string name && present.Contains(name, StringComparer.OrdinalIgnoreCase)) return name;
        }
        return null;
    }
}

/// <summary>A transport that finds the board each time it connects, so a move from USB to Wi-Fi is picked up.</summary>
public sealed class DiscoveringTransport : ITransport
{
    readonly Config _config;
    readonly Action<BoardEndpoint?>? _found;
    ITransport? _inner;

    public DiscoveringTransport(Config config, Action<BoardEndpoint?>? found = null)
    {
        _config = config;
        _found = found;
    }

    public bool SupportsBinary => _inner?.SupportsBinary ?? false;

    public async Task ConnectAsync(CancellationToken ct)
    {
        var ep = await Discovery.FindAsync(_config, TimeSpan.FromSeconds(3)).ConfigureAwait(false);
        _found?.Invoke(ep);
        if (ep is null) throw new IOException("Desk Buddy not found on the network or USB");
        _inner = ep.CreateTransport();
        await _inner.ConnectAsync(ct).ConfigureAwait(false);
    }

    public Task SendTextAsync(string json) => Inner.SendTextAsync(json);
    public Task SendBinaryAsync(byte[] frame) => Inner.SendBinaryAsync(frame);
    public IAsyncEnumerable<TransportMessage> ReadAsync(CancellationToken ct) => Inner.ReadAsync(ct);
    public ValueTask DisposeAsync() => _inner?.DisposeAsync() ?? ValueTask.CompletedTask;
    ITransport Inner => _inner ?? throw new InvalidOperationException("not connected");
}
