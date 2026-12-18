using System.Net;
using System.Net.Sockets;
using System.IO.Ports;

namespace DeskYolk.Core;

public sealed record BoardEndpoint(string? Host, int Port, string? SerialPort)
{
    public ITransport CreateTransport() => Host is not null ? new WsTransport(Host, Port) : new SerialTransport(SerialPort!);
    public override string ToString() => Host is not null ? $"{Host}:{Port}" : SerialPort!;
}

/// <summary>
/// Finds the board: a CH340 USB serial port first (see <see cref="DiscoveringTransport"/>), else
/// deskyolk.local over Wi-Fi (Windows 10+ resolves .local itself), else the manual address from settings.
/// </summary>
public static class Discovery
{
    public const string Hostname = "deskyolk.local";
    /// <summary>The board's name before the project was renamed, so a board on older firmware is still found (and can be updated).</summary>
    public const string LegacyHostname = "desk-buddy.local";
    public const int CompanionPort = 81;

    /// <summary>The board on Wi-Fi: deskyolk.local, else the manual address; null when neither is known.</summary>
    public static async Task<BoardEndpoint?> FindWifiAsync(Config config, TimeSpan timeout)
    {
        var names = await Task.WhenAll(ResolveAsync(Hostname, timeout), ResolveAsync(LegacyHostname, timeout)).ConfigureAwait(false);
        if (names.FirstOrDefault(ip => ip is not null) is { } ip)
            return new BoardEndpoint(ip, CompanionPort, null);
        if (!string.IsNullOrWhiteSpace(config.ManualAddress))
        {
            var (host, port) = SplitHostPort(config.ManualAddress.Trim());
            return new BoardEndpoint(host, port, null);
        }
        return null;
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

/// <summary>
/// A transport that finds the board each time it connects: USB when the cable is in and the board
/// answers on it, otherwise Wi-Fi. A move between the two is picked up on the next connect.
/// </summary>
public sealed class DiscoveringTransport : ITransport
{
    readonly Config _config;
    readonly Action<BoardEndpoint?>? _found;
    readonly Func<string?> _serialFinder;
    readonly Func<Config, Task<BoardEndpoint?>> _wifiFinder;
    readonly Func<BoardEndpoint, ITransport> _create;
    ITransport? _inner;

    public DiscoveringTransport(Config config, Action<BoardEndpoint?>? found = null, Func<string?>? serialFinder = null,
        Func<Config, Task<BoardEndpoint?>>? wifiFinder = null, Func<BoardEndpoint, ITransport>? create = null)
    {
        _config = config;
        _found = found;
        _serialFinder = serialFinder ?? Discovery.FindCh340Port;
        _wifiFinder = wifiFinder ?? (c => Discovery.FindWifiAsync(c, TimeSpan.FromSeconds(3)));
        _create = create ?? (ep => ep.CreateTransport());
    }

    public bool SupportsBinary => _inner?.SupportsBinary ?? false;

    public async Task ConnectAsync(CancellationToken ct)
    {
        if (_serialFinder() is { } port)
        {
            var usb = new BoardEndpoint(null, 0, port);
            var t = _create(usb);
            try
            {
                await t.ConnectAsync(ct).ConfigureAwait(false);
                _inner = t;
                _found?.Invoke(usb);
                return;
            }
            catch (Exception) when (!ct.IsCancellationRequested)
            {
                // Port busy (e.g. a serial monitor) or the board isn't answering on it: try Wi-Fi.
                await t.DisposeAsync().ConfigureAwait(false);
            }
        }
        var ep = await _wifiFinder(_config).ConfigureAwait(false);
        _found?.Invoke(ep);
        if (ep is null) throw new IOException("DeskYolk not found on USB or the network");
        _inner = _create(ep);
        await _inner.ConnectAsync(ct).ConfigureAwait(false);
    }

    public Task SendTextAsync(string json) => Inner.SendTextAsync(json);
    public Task SendBinaryAsync(byte[] frame) => Inner.SendBinaryAsync(frame);
    public IAsyncEnumerable<TransportMessage> ReadAsync(CancellationToken ct) => Inner.ReadAsync(ct);
    public ValueTask DisposeAsync() => _inner?.DisposeAsync() ?? ValueTask.CompletedTask;
    ITransport Inner => _inner ?? throw new InvalidOperationException("not connected");
}

/// <summary>
/// Decides when a Wi-Fi session should give way to USB: once each time the cable is plugged in, so a
/// port that doesn't work (busy, or the board not answering) isn't retried until it is replugged.
/// </summary>
public sealed class UsbPreference
{
    string? _tried;

    public bool ShouldSwitch(BoardEndpoint? current, bool connected, string? usbPort)
    {
        if (usbPort is null) { _tried = null; return false; }
        if (!connected || current is not { Host: not null } || usbPort == _tried) return false;
        _tried = usbPort;
        return true;
    }
}
