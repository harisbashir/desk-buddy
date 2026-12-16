using DeskBuddy.Core.Bambu;
using DeskBuddy.Core;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core.Tests;

sealed class FakeLauncher : ILauncher
{
    public List<AppEntry> Launched { get; } = new();
    public LaunchResult Result { get; set; } = LaunchResult.Ok;
    public Func<AppEntry, byte[]?> Icon { get; set; } = a => Enumerable.Repeat((byte)a.Name.Length, 48 * 48 * 4).ToArray();
    public LaunchResult Launch(AppEntry app) { Launched.Add(app); return Result; }
    public byte[]? IconRgba48(AppEntry app) => Icon(app);
}

public class LauncherTests
{
    static async Task<(Rig rig, FakeLauncher launcher, Engine engine)> StartAsync(Config? config = null)
    {
        var rig = await Rig.ConnectedAsync();
        var launcher = new FakeLauncher();
        var engine = new Engine(rig.Conn, new FakeStats(), new FakeMedia(), launcher, config ?? new Config(), rig.Time);
        _ = engine.RunAsync(rig.Token);
        await Wait.Until(() => rig.Current.SentTypes().Contains("apps"), "apps");
        return (rig, launcher, engine);
    }

    [Fact]
    public async Task Connect_SendsIconsBeforeApps()
    {
        var (rig, _, _) = await StartAsync();
        await using var __ = rig;
        var apps = rig.Current.LastSent("apps").GetProperty("apps");
        Assert.Equal(3, apps.GetArrayLength());
        Assert.Equal(0, apps[0].GetProperty("slot").GetInt32());
        Assert.Equal("Spotify", apps[0].GetProperty("name").GetString());
        var iconFrames = rig.Current.SentBinary.Where(f => f[0] == 0x02).ToList();
        Assert.Equal(3, iconFrames.Count);
        var ids = apps.EnumerateArray().Select(a => a.GetProperty("icon_id").GetUInt32()).ToList();
        Assert.Equal(ids, iconFrames.Select(f => BitConverter.ToUInt32(f, 1)));
        Assert.All(ids, id => Assert.NotEqual(0u, id));
        Assert.Equal(3, ids.Distinct().Count());
    }

    [Fact]
    public async Task Connect_SendsDisplayConfig()
    {
        var (rig, _, _) = await StartAsync(new Config { Brightness = 150, IdleDimS = 60, MoonrakerUrl = "http://printer.lan:7125" });
        await using var __ = rig;
        await Wait.Until(() => rig.Current.SentTypes().Contains("config"), "config");
        var c = rig.Current.LastSent("config");
        Assert.Equal(150, c.GetProperty("display").GetProperty("brightness").GetInt32());
        Assert.Equal(60, c.GetProperty("display").GetProperty("idle_dim_s").GetInt32());
        Assert.Equal("http://printer.lan:7125", c.GetProperty("moonraker").GetProperty("url").GetString());
    }

    [Fact]
    public async Task Connect_NeverSendsBambuSecrets()
    {
        var rig = await Rig.ConnectedAsync();
        await using var __ = rig;
        var config = new Config { BambuSerial = "SER1", BambuRegion = "china" };
        _ = new Engine(rig.Conn, new FakeStats(), new FakeMedia(), new FakeLauncher(), config, rig.Time).RunAsync(rig.Token);
        await Wait.Until(() => rig.Current.SentTypes().Contains("config"), "config");
        Assert.False(rig.Current.LastSent("config").TryGetProperty("bambu", out _));
    }

    [Fact]
    public async Task Connect_SendsBambuStatus_ThenEveryChange()
    {
        var rig = await Rig.ConnectedAsync();
        await using var __ = rig;
        var bambu = new FakeBambu { Current = BambuStatus.NotSetUp with { Phase = BambuPhase.Idle } };
        _ = new Engine(rig.Conn, new FakeStats(), new FakeMedia(), new FakeLauncher(), new Config(), rig.Time, bambu).RunAsync(rig.Token);
        await Wait.Until(() => rig.Current.SentTypes().Contains("bambu"), "bambu");
        Assert.Equal("idle", rig.Current.LastSent("bambu").GetProperty("phase").GetString());
        bambu.Raise(BambuStatus.NotSetUp with { Phase = BambuPhase.Printing, Pct = 12 });
        await Wait.Until(() => rig.Current.LastSent("bambu").GetProperty("pct").GetInt32() == 12, "change");
        Assert.Equal("printing", rig.Current.LastSent("bambu").GetProperty("phase").GetString());
    }

    [Fact]
    public async Task MissingIcon_SendsIdZero()
    {
        var rig = await Rig.ConnectedAsync();
        await using var __ = rig;
        var launcher = new FakeLauncher { Icon = _ => null };
        _ = new Engine(rig.Conn, new FakeStats(), new FakeMedia(), launcher, new Config(), rig.Time).RunAsync(rig.Token);
        await Wait.Until(() => rig.Current.SentTypes().Contains("apps"), "apps");
        Assert.Empty(rig.Current.SentBinary.Where(f => f[0] == 0x02));
        Assert.All(rig.Current.LastSent("apps").GetProperty("apps").EnumerateArray(),
            a => Assert.Equal(0u, a.GetProperty("icon_id").GetUInt32()));
    }

    [Fact]
    public async Task Launch_ConfiguredSlot_Launches()
    {
        var (rig, launcher, _) = await StartAsync();
        await using var __ = rig;
        rig.Current.Board("""{"t":"cmd","cmd":"app.launch","slot":1}""");
        await Wait.Until(() => launcher.Launched.Count == 1, "launch");
        Assert.Equal("WhatsApp", launcher.Launched[0].Name);
    }

    [Fact]
    public async Task Launch_SlotOutOfRange_Ignored()
    {
        var (rig, launcher, _) = await StartAsync();
        await using var __ = rig;
        rig.Current.Board("""{"t":"cmd","cmd":"app.launch","slot":3}""");
        rig.Current.Board("""{"t":"cmd","cmd":"app.launch","slot":-1}""");
        rig.Current.Board("""{"t":"cmd","cmd":"app.launch"}""");
        rig.Current.Board("""{"t":"cmd","cmd":"app.launch","slot":0}""");
        await Wait.Until(() => launcher.Launched.Count == 1, "valid launch");
        await Task.Delay(30);
        Assert.Single(launcher.Launched);
        Assert.Equal("Spotify", launcher.Launched[0].Name);
    }

    [Fact]
    public async Task Launch_NotFound_RaisesNotification()
    {
        var (rig, launcher, engine) = await StartAsync();
        await using var __ = rig;
        string? notice = null;
        engine.Notice += n => notice = n;
        launcher.Result = LaunchResult.NotFound;
        rig.Current.Board("""{"t":"cmd","cmd":"app.launch","slot":2}""");
        await Wait.Until(() => notice is not null, "notice");
        Assert.Contains("Gmail", notice);
    }

    [Fact]
    public async Task SettingsChanged_ResendsAppsAndConfig()
    {
        var config = new Config();
        var (rig, _, engine) = await StartAsync(config);
        await using var __ = rig;
        config.Apps.RemoveAt(2);
        await engine.SettingsChangedAsync();
        Assert.Equal(2, rig.Current.LastSent("apps").GetProperty("apps").GetArrayLength());
        Assert.Equal(2, rig.Current.SentTypes().Count(t => t == "config"));
    }
}

sealed class FakeBambu : DeskBuddy.Core.Bambu.IBambuSource
{
    public BambuStatus Current { get; set; } = BambuStatus.NotSetUp;
    public event Action<BambuStatus>? Changed;
    public void Raise(BambuStatus s) { Current = s; Changed?.Invoke(s); }
}
