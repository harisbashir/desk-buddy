using DeskBuddy.Core;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core.Tests;

sealed class FakePc : IPcControl
{
    public event Action? Changed;
    public PcControlState Current { get; set; } = new(false, false, "Speakers", "0A:1B:2C:3D:4E:5F");
    public List<string> Calls { get; } = new();
    public void Raise(PcControlState s) { Current = s; Changed?.Invoke(); }
    public void MicToggle() { lock (Calls) Calls.Add("mic"); }
    public void MuteToggle() { lock (Calls) Calls.Add("mute"); }
    public void OutputNext() { lock (Calls) Calls.Add("output"); }
    public void Lock() { lock (Calls) Calls.Add("lock"); }
    public void Sleep() { lock (Calls) Calls.Add("sleep"); }
    public void Screenshot() { lock (Calls) Calls.Add("screenshot"); }
    public void OpenMusicApp() { lock (Calls) Calls.Add("music"); }
}

sealed class FakeWeather : IWeatherSource
{
    public event Action? Changed;
    public Weather? Current { get; set; }
    public DateTimeOffset? FetchedAt { get; set; }
    public void Raise(Weather? w) { Current = w; Changed?.Invoke(); }
}

public class EngineDashboardTests
{
    static int Count(FakeTransport t, string type) => t.SentTypes().Count(x => x == type);

    static async Task<(Rig rig, FakePc pc, FakeWeather wx, Config config)> StartAsync(Config? config = null)
    {
        var rig = await Rig.ConnectedAsync();
        var pc = new FakePc();
        var wx = new FakeWeather();
        config ??= new Config();
        var engine = new Engine(rig.Conn, new FakeStats(), new FakeMedia(), new FakeLauncher(), config, rig.Time, pc: pc, weather: wx)
        {
            Clock24h = () => false,
        };
        _ = engine.RunAsync(rig.Token);
        await Wait.Until(() => Count(rig.Current, "env") == 1 && Count(rig.Current, "pcctl") == 1, "session env + pcctl");
        return (rig, pc, wx, config);
    }

    [Fact]
    public async Task Connect_SendsEnvWithClock()
    {
        var (rig, _, _, _) = await StartAsync();
        await using var _r = rig;
        var e = rig.Current.LastSent("env");
        Assert.Equal(rig.Time.GetUtcNow().ToUnixTimeSeconds(), e.GetProperty("now").GetInt64());
        Assert.Equal((int)rig.Time.LocalTimeZone.GetUtcOffset(rig.Time.GetUtcNow()).TotalSeconds, e.GetProperty("utc_offset_s").GetInt32());
        Assert.False(e.GetProperty("h24").GetBoolean());
        Assert.False(e.TryGetProperty("wx", out _));
    }

    [Fact]
    public async Task Env_ResentEveryTenMinutes()
    {
        var (rig, _, _, _) = await StartAsync();
        await using var _r = rig;
        rig.Time.Advance(TimeSpan.FromMinutes(10));
        await Wait.Until(() => Count(rig.Current, "env") == 2, "second env");
    }

    [Fact]
    public async Task WeatherChange_SendsEnvWithWeather()
    {
        var (rig, _, wx, _) = await StartAsync();
        await using var _r = rig;
        wx.Raise(new Weather(21.5f, 24f, 15f, "partly", true, "Springfield"));
        await Wait.Until(() => Count(rig.Current, "env") == 2, "env with weather");
        var w = rig.Current.LastSent("env").GetProperty("wx");
        Assert.Equal("partly", w.GetProperty("kind").GetString());
        Assert.Equal("Springfield", w.GetProperty("place").GetString());
    }

    [Fact]
    public async Task Env_SendsWeatherAge_FromLastSuccessfulFetch()
    {
        var (rig, _, wx, _) = await StartAsync();
        await using var _r = rig;
        wx.FetchedAt = rig.Time.GetUtcNow() - TimeSpan.FromMinutes(30);
        wx.Raise(new Weather(21.5f, 24f, 15f, "partly", true, "Springfield"));
        await Wait.Until(() => Count(rig.Current, "env") == 2, "env with weather");
        Assert.Equal(1800, rig.Current.LastSent("env").GetProperty("wx").GetProperty("age").GetInt32());
        rig.Time.Advance(TimeSpan.FromMinutes(10));  // fetches keep failing: the resend carries the true age
        await Wait.Until(() => Count(rig.Current, "env") == 3, "resent env");
        Assert.Equal(2400, rig.Current.LastSent("env").GetProperty("wx").GetProperty("age").GetInt32());
    }

    [Fact]
    public async Task Connect_SendsPcCtl_WithHomeActions()
    {
        var (rig, _, _, _) = await StartAsync(new Config { HomeActions = ["lock", "screenshot", "mute"] });
        await using var _r = rig;
        var p = rig.Current.LastSent("pcctl");
        Assert.False(p.GetProperty("mic").GetBoolean());
        Assert.Equal("Speakers", p.GetProperty("out").GetString());
        Assert.Equal("0A:1B:2C:3D:4E:5F", p.GetProperty("mac").GetString());
        Assert.Equal(["lock", "screenshot", "mute"], p.GetProperty("home").EnumerateArray().Select(x => x.GetString()!).ToArray());
    }

    [Fact]
    public async Task PcChange_SendsPcCtl()
    {
        var (rig, pc, _, _) = await StartAsync();
        await using var _r = rig;
        pc.Raise(new PcControlState(null, true, "Headphones", null));
        await Wait.Until(() => Count(rig.Current, "pcctl") == 2, "pcctl");
        var p = rig.Current.LastSent("pcctl");
        Assert.Equal(System.Text.Json.JsonValueKind.Null, p.GetProperty("mic").ValueKind);
        Assert.True(p.GetProperty("muted").GetBoolean());
        Assert.Equal("Headphones", p.GetProperty("out").GetString());
    }

    [Fact]
    public async Task SettingsChanged_ResendsPcCtl()
    {
        var (rig, _, _, config) = await StartAsync();
        await using var _r = rig;
        config.HomeActions = ["sleep", "mic", "output"];
        var engine = new Engine(rig.Conn, new FakeStats(), new FakeMedia(), new FakeLauncher(), config, rig.Time, pc: new FakePc());
        await engine.SettingsChangedAsync();
        await Wait.Until(() => Count(rig.Current, "pcctl") == 2, "pcctl");
        Assert.Equal("sleep", rig.Current.LastSent("pcctl").GetProperty("home")[0].GetString());
    }

    [Theory]
    [InlineData("pc.mic_toggle", "mic")]
    [InlineData("pc.mute_toggle", "mute")]
    [InlineData("pc.output_next", "output")]
    [InlineData("pc.lock", "lock")]
    [InlineData("pc.sleep", "sleep")]
    [InlineData("pc.screenshot", "screenshot")]
    [InlineData("media.open", "music")]
    public async Task PcCommands_ReachControl(string cmd, string call)
    {
        var (rig, pc, _, _) = await StartAsync();
        await using var _r = rig;
        rig.Current.Board($$"""{"t":"cmd","cmd":"{{cmd}}"}""");
        await Wait.Until(() => { lock (pc.Calls) return pc.Calls.Count == 1; }, cmd);
        Assert.Equal(call, pc.Calls[0]);
    }
}
