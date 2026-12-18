using DeskBuddy.Core;

namespace DeskBuddy.Core.Tests;

public class SensorPickTests
{
    [Fact]
    public void Memory_PrefersPhysicalOverVirtual()
    {
        // LibreHardwareMonitor lists both with the same sensor names; the virtual one is the commit charge.
        Assert.Equal(1, SensorPick.PhysicalMemory(["Virtual Memory", "Total Memory"]));
    }

    [Fact]
    public void Memory_SkipsVirtualWhenThePhysicalOneHasAnotherName()
    {
        Assert.Equal(1, SensorPick.PhysicalMemory(["Virtual Memory", "Generic Memory"]));
    }

    [Fact]
    public void Memory_NoneWhenOnlyVirtual()
    {
        Assert.Null(SensorPick.PhysicalMemory(["Virtual Memory"]));
    }

    [Fact]
    public void CpuFan_PrefersTheFanNamedCpu()
    {
        Assert.Equal(1180f, SensorPick.CpuFan([("Chassis Fan #1", 900f), ("CPU Fan", 1180f), ("CPU Optional", 0f)]));
    }

    [Fact]
    public void CpuFan_SkipsCpuNamedFansWithoutAReading()
    {
        Assert.Equal(1500f, SensorPick.CpuFan([("CPU Fan", null), ("CPU Fan #2 / Pump", 1500f)]));
    }

    [Fact]
    public void CpuFan_FallsBackToTheFirstSpinningFan()
    {
        // Generic Super I/O chips name fans "Fan #1", "Fan #2"…: an unconnected header reads 0.
        Assert.Equal(1020f, SensorPick.CpuFan([("Fan #1", 0f), ("Fan #2", 1020f), ("Fan #3", 800f)]));
    }

    [Fact]
    public void CpuFan_NullWhenNoFans()
    {
        Assert.Null(SensorPick.CpuFan([]));
        Assert.Null(SensorPick.CpuFan([("Fan #1", null)]));
    }

    [Fact]
    public void GpuFan_TakesTheFastestFan()
    {
        Assert.Equal(1650f, SensorPick.GpuFan([("GPU Fan 1", 1600f), ("GPU Fan 2", 1650f)]));
    }

    [Fact]
    public void GpuFan_ZeroIsAStoppedFanNotUnknown()
    {
        Assert.Equal(0f, SensorPick.GpuFan([("GPU Fan", 0f)]));
        Assert.Null(SensorPick.GpuFan([("GPU Fan", null)]));
    }
}
