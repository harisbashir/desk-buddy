using DeskBuddy.Core;

namespace DeskBuddy.Core.Tests;

public class TransportDiscoveryTests
{
    static readonly BoardEndpoint Wifi = new("192.0.2.10", 81, null);

    sealed class Rig
    {
        public string? Usb;
        public BoardEndpoint? WifiResult = Wifi;
        public bool UsbFails;
        public readonly List<BoardEndpoint> Tried = new();
        public BoardEndpoint? Found;
        public int WifiLookups;

        public DiscoveringTransport Transport() => new(new Config(), ep => Found = ep,
            serialFinder: () => Usb,
            wifiFinder: _ => { WifiLookups++; return Task.FromResult(WifiResult); },
            create: ep => { Tried.Add(ep); return new FakeTransport { FailConnect = ep.SerialPort is not null && UsbFails }; });
    }

    [Fact]
    public async Task PrefersUsb_WithoutLookingForWifi()
    {
        var rig = new Rig { Usb = "COM5" };
        await rig.Transport().ConnectAsync(CancellationToken.None);
        Assert.Equal("COM5", rig.Found?.SerialPort);
        Assert.Equal(0, rig.WifiLookups);
    }

    [Fact]
    public async Task FallsBackToWifi_WhenUsbDoesNotAnswer()
    {
        var rig = new Rig { Usb = "COM5", UsbFails = true };
        await rig.Transport().ConnectAsync(CancellationToken.None);
        Assert.Equal(Wifi, rig.Found);
        Assert.Equal(new[] { "COM5", null }, rig.Tried.Select(e => e.SerialPort));
    }

    [Fact]
    public async Task UsesWifi_WhenNoUsb()
    {
        var rig = new Rig();
        await rig.Transport().ConnectAsync(CancellationToken.None);
        Assert.Equal(Wifi, rig.Found);
    }

    [Fact]
    public async Task Throws_WhenNothingFound()
    {
        var rig = new Rig { WifiResult = null };
        await Assert.ThrowsAsync<IOException>(() => rig.Transport().ConnectAsync(CancellationToken.None));
        Assert.Null(rig.Found);
    }

    [Fact]
    public void UsbPreference_SwitchesOncePerPlugIn()
    {
        var p = new UsbPreference();
        var usb = new BoardEndpoint(null, 0, "COM5");
        Assert.False(p.ShouldSwitch(Wifi, connected: true, usbPort: null));
        Assert.True(p.ShouldSwitch(Wifi, connected: true, usbPort: "COM5"));
        Assert.False(p.ShouldSwitch(Wifi, connected: true, usbPort: "COM5"));  // USB didn't work: stay on Wi-Fi
        Assert.False(p.ShouldSwitch(usb, connected: true, usbPort: "COM5"));
        Assert.False(p.ShouldSwitch(Wifi, connected: true, usbPort: null));     // unplugged
        Assert.True(p.ShouldSwitch(Wifi, connected: true, usbPort: "COM5"));    // plugged in again
    }

    [Fact]
    public void UsbPreference_WaitsWhileNotConnected()
    {
        var p = new UsbPreference();
        Assert.False(p.ShouldSwitch(Wifi, connected: false, usbPort: "COM5"));
        Assert.False(p.ShouldSwitch(null, connected: false, usbPort: "COM5"));
        Assert.True(p.ShouldSwitch(Wifi, connected: true, usbPort: "COM5"));
    }
}
