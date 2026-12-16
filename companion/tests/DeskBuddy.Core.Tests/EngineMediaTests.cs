using DeskBuddy.Core;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core.Tests;

sealed class FakeMedia : IMediaSource
{
    public event Action<MediaInfo, byte[]?>? Changed;
    public MediaInfo Current { get; set; } = MediaInfo.Nothing;
    public byte[]? CurrentArt { get; set; }
    public List<string> Calls { get; } = new();
    public void Raise(MediaInfo m, byte[]? art) { Current = m; CurrentArt = art; Changed?.Invoke(m, art); }
    public Task PlayPauseAsync() { Calls.Add("playpause"); return Task.CompletedTask; }
    public Task NextAsync() { Calls.Add("next"); return Task.CompletedTask; }
    public Task PreviousAsync() { Calls.Add("prev"); return Task.CompletedTask; }
    public Task SetVolumeAsync(byte percent) { Calls.Add($"volume {percent}"); return Task.CompletedTask; }
}

public class EngineMediaTests
{
    static readonly MediaInfo Song = new("Song", "Artist", "Spotify", true, 10, 200, 40, 0);
    static byte[] Art(byte fill) => Enumerable.Repeat(fill, 96 * 96 * 4).ToArray();

    static async Task<(Rig rig, FakeMedia media)> StartAsync()
    {
        var rig = await Rig.ConnectedAsync();
        var media = new FakeMedia();
        _ = new Engine(rig.Conn, new FakeStats(), media, new FakeLauncher(), new Config(), rig.Time).RunAsync(rig.Token);
        await Wait.Until(() => rig.Current.SentTypes().Contains("media"), "initial media");
        return (rig, media);
    }

    static List<byte[]> ArtFrames(FakeTransport t) { lock (t.SentBinary) return t.SentBinary.Where(f => f[0] == 0x01).ToList(); }

    static int Count(FakeTransport t, string type) => t.SentTypes().Count(x => x == type);

    [Fact]
    public async Task MediaChange_SendsMedia()
    {
        var (rig, media) = await StartAsync();
        await using var _ = rig;
        media.Raise(Song, null);
        await Wait.Until(() => Count(rig.Current, "media") == 2, "media");
        var m = rig.Current.LastSent("media");
        Assert.Equal("Song", m.GetProperty("title").GetString());
        Assert.True(m.GetProperty("playing").GetBoolean());
        Assert.Equal(0u, m.GetProperty("art_id").GetUInt32());
    }

    [Fact]
    public async Task NewArt_SendsFrameWithNewId()
    {
        var (rig, media) = await StartAsync();
        await using var _ = rig;
        media.Raise(Song, Art(0x80));
        await Wait.Until(() => Count(rig.Current, "media") == 2, "media");
        Assert.Single(ArtFrames(rig.Current));
        var frame = ArtFrames(rig.Current)[0];
        Assert.Equal(0x01, frame[0]);
        var id = BitConverter.ToUInt32(frame, 1);
        Assert.NotEqual(0u, id);
        Assert.Equal(id, rig.Current.LastSent("media").GetProperty("art_id").GetUInt32());

        media.Raise(Song with { Title = "Next song" }, Art(0x10));
        await Wait.Until(() => Count(rig.Current, "media") == 3, "media 2");
        Assert.Equal(2, ArtFrames(rig.Current).Count);
        Assert.NotEqual(id, rig.Current.LastSent("media").GetProperty("art_id").GetUInt32());
    }

    [Fact]
    public async Task SameArt_NotResent()
    {
        var (rig, media) = await StartAsync();
        await using var _ = rig;
        media.Raise(Song, Art(0x80));
        media.Raise(Song with { PositionS = 11 }, Art(0x80));
        await Wait.Until(() => Count(rig.Current, "media") == 3, "media");
        Assert.Single(ArtFrames(rig.Current));
        Assert.NotEqual(0u, rig.Current.LastSent("media").GetProperty("art_id").GetUInt32());
    }

    [Fact]
    public async Task NoSession_SendsNotPlayingEmpty()
    {
        var (rig, media) = await StartAsync();
        await using var _ = rig;
        var first = rig.Current.LastSent("media");
        Assert.False(first.GetProperty("playing").GetBoolean());
        Assert.Equal("", first.GetProperty("title").GetString());
        media.Raise(Song, Art(1));
        media.Raise(MediaInfo.Nothing, null);
        await Wait.Until(() => Count(rig.Current, "media") == 3, "media");
        Assert.Equal("", rig.Current.LastSent("media").GetProperty("title").GetString());
        Assert.Equal(0u, rig.Current.LastSent("media").GetProperty("art_id").GetUInt32());
    }

    [Fact]
    public async Task VolumeCommand_ClampedTo100()
    {
        var (rig, media) = await StartAsync();
        await using var _ = rig;
        rig.Current.Board("""{"t":"cmd","cmd":"media.volume","value":250}""");
        rig.Current.Board("""{"t":"cmd","cmd":"media.volume","value":-5}""");
        rig.Current.Board("""{"t":"cmd","cmd":"media.next"}""");
        rig.Current.Board("""{"t":"cmd","cmd":"media.prev"}""");
        rig.Current.Board("""{"t":"cmd","cmd":"media.playpause"}""");
        await Wait.Until(() => media.Calls.Count == 5, "commands");
        Assert.Equal(new[] { "volume 100", "volume 0", "next", "prev", "playpause" }, media.Calls);
    }

    [Fact]
    public async Task Reconnect_ResendsMediaAndArt()
    {
        var (rig, media) = await StartAsync();
        await using var _ = rig;
        media.Raise(Song, Art(0x80));
        await Wait.Until(() => ArtFrames(rig.Current).Count == 1, "art");
        rig.Current.Drop();
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Offline, "offline");
        rig.Time.Advance(TimeSpan.FromSeconds(1));
        await Wait.Until(() => rig.Attempts == 2 && rig.Current.Connected, "reconnect");
        rig.Current.Board(Rig.Hello(true));
        rig.Current.Board("""{"t":"auth_ok"}""");
        await Wait.Until(() => rig.Current.SentTypes().Contains("media") && ArtFrames(rig.Current).Count == 1, "resend");
        Assert.Equal("Song", rig.Current.LastSent("media").GetProperty("title").GetString());
    }

    [Fact]
    public async Task OverUsb_SendsMediaWithoutArt()
    {
        await using var rig = new Rig(Rig.StoredKey);
        rig.Next.Enqueue(new FakeTransport { SupportsBinary = false });
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Rig.Hello(true));
        rig.Current.Board("""{"t":"auth_ok"}""");
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Connected, "connected");
        var media = new FakeMedia();
        _ = new Engine(rig.Conn, new FakeStats(), media, new FakeLauncher(), new Config(), rig.Time).RunAsync(rig.Token);
        media.Raise(Song, Art(0x80));
        await Wait.Until(() => rig.Current.SentTypes().Count(x => x == "media") >= 1 &&
                               rig.Current.LastSent("media").GetProperty("title").GetString() == "Song", "media");
        Assert.Empty(ArtFrames(rig.Current));
        Assert.Equal(0u, rig.Current.LastSent("media").GetProperty("art_id").GetUInt32());
    }
}
