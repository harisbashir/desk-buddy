using System.Net.NetworkInformation;
using DeskBuddy.Core;

namespace DeskBuddy.Core.Tests;

public class WakeMacTests
{
    [Fact]
    public void Format_ColonSeparatedUpperHex() =>
        Assert.Equal("0A:1B:2C:3D:4E:5F", WakeMac.Format(PhysicalAddress.Parse("0a-1b-2c-3d-4e-5f")));

    [Fact]
    public void Format_RejectsNonEthernetLength() =>
        Assert.Null(WakeMac.Format(new PhysicalAddress([1, 2, 3, 4])));

    [Fact]
    public void Format_RejectsAllZero() =>
        Assert.Null(WakeMac.Format(new PhysicalAddress(new byte[6])));

    [Fact]
    public void Find_DoesNotThrow() => _ = WakeMac.Find();
}
