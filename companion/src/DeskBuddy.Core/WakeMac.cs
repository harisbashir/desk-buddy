using System.Net.NetworkInformation;
using System.Net.Sockets;

namespace DeskBuddy.Core;

/// <summary>The address the board sends Wake-on-LAN packets to: the network card this PC uses for its
/// network, wired preferred (Wi-Fi rarely wakes a sleeping PC).</summary>
public static class WakeMac
{
    /// <summary>AA:BB:CC:DD:EE:FF of the connected card with a default gateway, or null.</summary>
    public static string? Find()
    {
        try
        {
            var candidates = NetworkInterface.GetAllNetworkInterfaces()
                .Where(n => n.OperationalStatus == OperationalStatus.Up &&
                            n.NetworkInterfaceType is not (NetworkInterfaceType.Loopback or NetworkInterfaceType.Tunnel or NetworkInterfaceType.Ppp) &&
                            n.GetIPProperties().GatewayAddresses.Any(g => g.Address.AddressFamily == AddressFamily.InterNetwork &&
                                                                          !g.Address.Equals(System.Net.IPAddress.Any)))
                .OrderBy(n => n.NetworkInterfaceType == NetworkInterfaceType.Wireless80211 ? 1 : 0);
            foreach (var n in candidates)
                if (Format(n.GetPhysicalAddress()) is { } mac) return mac;
        }
        catch (NetworkInformationException) { }
        return null;
    }

    public static string? Format(PhysicalAddress a)
    {
        var b = a.GetAddressBytes();
        if (b.Length != 6 || b.All(x => x == 0)) return null;
        return string.Join(":", b.Select(x => x.ToString("X2")));
    }
}
