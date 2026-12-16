using DeskBuddy.Core;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core.Tests;

sealed class FakeStats : IStatsSource
{
    public int Reads;
    public PcStats Read()
    {
        Interlocked.Increment(ref Reads);
        return new PcStats(12.5f, null, 40f, 55f, 8000, 32000, 2000, 12000, "RTX Test");
    }
    public void Dispose() { }
}

public class EngineStatsTests
{
    static int StatsSent(FakeTransport t) => t.SentTypes().Count(x => x == "stats");

    [Fact]
    public async Task SendsStatsEverySecond_WhenConnected()
    {
        await using var rig = await Rig.ConnectedAsync();
        var engine = new Engine(rig.Conn, new FakeStats(), new FakeMedia(), new FakeLauncher(), new Config(), rig.Time);
        var run = engine.RunAsync(rig.Token);
        for (int i = 1; i <= 3; i++)
        {
            rig.Time.Advance(TimeSpan.FromSeconds(1));
            await Wait.Until(() => StatsSent(rig.Current) == i, $"stats #{i}");
        }
        var s = rig.Current.LastSent("stats");
        Assert.Equal(12.5, s.GetProperty("cpu_load").GetDouble());
        Assert.False(s.TryGetProperty("cpu_temp", out _));
        Assert.Equal("RTX Test", s.GetProperty("gpu_name").GetString());
    }

    [Fact]
    public async Task NoStats_WhenNotConnected()
    {
        await using var rig = new Rig(key: null);
        var stats = new FakeStats();
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Rig.Hello(false));
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.NeedsPairing, "needs pairing");
        var engine = new Engine(rig.Conn, stats, new FakeMedia(), new FakeLauncher(), new Config(), rig.Time);
        var run = engine.RunAsync(rig.Token);
        for (int i = 0; i < 3; i++) { rig.Time.Advance(TimeSpan.FromSeconds(1)); await Task.Delay(20); }
        Assert.Equal(0, StatsSent(rig.Current));
        Assert.Equal(0, stats.Reads);
    }

    [Fact]
    public async Task NoStats_WhenPaused_ResumesAfter()
    {
        var rig = await Rig.ConnectedAsync();
        await using var _ = rig;
        var engine = new Engine(rig.Conn, new FakeStats(), new FakeMedia(), new FakeLauncher(), new Config(), rig.Time) { Paused = true };
        var run = engine.RunAsync(rig.Token);
        for (int i = 0; i < 3; i++) { rig.Time.Advance(TimeSpan.FromSeconds(1)); await Task.Delay(20); }
        Assert.Equal(0, StatsSent(rig.Current));

        engine.Paused = false;
        rig.Time.Advance(TimeSpan.FromSeconds(1));
        await Wait.Until(() => StatsSent(rig.Current) >= 1, "stats after resume");
    }
}
