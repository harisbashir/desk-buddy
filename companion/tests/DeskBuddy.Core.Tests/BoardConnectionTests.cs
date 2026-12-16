using DeskBuddy.Core;
using DeskBuddy.Protocol;
using Microsoft.Extensions.Time.Testing;

namespace DeskBuddy.Core.Tests;

public class BoardConnectionTests
{
    const string Nonce = Rig.Nonce;
    static readonly byte[] StoredKey = Rig.StoredKey;
    static string Hello(bool paired) => Rig.Hello(paired);

    [Fact]
    public async Task Connects_Authenticates_WithStoredKey()
    {
        await using var rig = new Rig(StoredKey);
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Hello(true));
        await Wait.Until(() => rig.Current.SentTypes().Contains("auth"), "auth");
        Assert.Equal(new[] { "hello", "auth" }, rig.Current.SentTypes());
        Assert.Equal(Pairing.Mac(StoredKey, Nonce), rig.Current.LastSent("auth").GetProperty("mac").GetString());
        rig.Current.Board("""{"t":"auth_ok"}""");
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Connected, "connected");
    }

    [Fact]
    public async Task HelloMidSession_BoardRestarted_ReportsReconnectAndKeepsKey()
    {
        // Over USB the link survives a board restart (e.g. after a firmware update): the board's
        // fresh hello is the only sign, and it may be followed by "unauthorized" for a stats line.
        await using var rig = new Rig(StoredKey);
        var seen = new List<ConnectionStatus>();
        rig.Conn.StatusChanged += s => { lock (seen) seen.Add(s); };
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Hello(true));
        await Wait.Until(() => rig.Current.SentTypes().Contains("auth"), "auth");
        rig.Current.Board("""{"t":"auth_ok"}""");
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Connected, "connected");
        lock (seen) seen.Clear();

        rig.Current.Board(Hello(true));
        rig.Current.Board("""{"t":"error","code":"unauthorized"}""");
        await Wait.Until(() => rig.Current.SentTypes().Count(t => t == "auth") == 2, "auth again");
        rig.Current.Board("""{"t":"auth_ok"}""");
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Connected, "connected again");
        lock (seen) Assert.Equal(new[] { ConnectionStatus.Connecting, ConnectionStatus.Connected }, seen);
        Assert.Equal(StoredKey, rig.Keys.Key);
        Assert.DoesNotContain("pair_request", rig.Current.SentTypes());
    }

    [Fact]
    public async Task UnknownBoard_RaisesNeedsPairing()
    {
        await using var rig = new Rig(key: null);
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Hello(false));
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.NeedsPairing, "needs pairing");
        Assert.DoesNotContain("auth", rig.Current.SentTypes());
        await Wait.Until(() => rig.Current.SentTypes().Contains("pair_request"), "pair_request");
    }

    [Fact]
    public async Task Pair_StoresKey_ThenAuthenticates()
    {
        await using var rig = new Rig(key: null);
        int? shownFor = null;
        rig.Conn.PairCodeRequested += s => shownFor = s;
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Hello(false));
        await Wait.Until(() => rig.Current.SentTypes().Contains("pair_request"), "pair_request");
        rig.Current.Board("""{"t":"pair_code","digits":6,"expires_s":120}""");
        await Wait.Until(() => shownFor == 120, "pair code prompt");

        var t = rig.Current;
        t.TextSent += json => { if (json.Contains("pair_confirm")) t.Board("""{"t":"paired"}"""); };
        Assert.True(await rig.Conn.PairAsync(123456));

        var confirm = t.LastSent("pair_confirm");
        var clientNonce = confirm.GetProperty("nonce").GetString()!;
        var key = Pairing.DeriveKey(123456, clientNonce);
        Assert.Equal(Pairing.Mac(key, Nonce), confirm.GetProperty("mac").GetString());
        Assert.Equal(key, rig.Keys.Key);
        Assert.Equal(ConnectionStatus.Connected, rig.Conn.Status);
    }

    [Fact]
    public async Task Pair_WrongCode_ReturnsFalse_KeepsNoKey()
    {
        await using var rig = new Rig(key: null);
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Hello(false));
        await Wait.Until(() => rig.Current.SentTypes().Contains("pair_request"), "pair_request");
        var t = rig.Current;
        t.TextSent += json => { if (json.Contains("pair_confirm")) t.Board("""{"t":"error","code":"unauthorized"}"""); };
        Assert.False(await rig.Conn.PairAsync(111111));
        Assert.Null(rig.Keys.Key);
        Assert.Equal(ConnectionStatus.NeedsPairing, rig.Conn.Status);
    }

    [Fact]
    public async Task TransportDrop_ReconnectsWithBackoff()
    {
        await using var rig = new Rig(StoredKey);
        rig.Next.Enqueue(new FakeTransport { FailConnect = true });
        rig.Next.Enqueue(new FakeTransport { FailConnect = true });
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1, "first attempt");
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Offline, "offline");

        rig.Time.Advance(TimeSpan.FromMilliseconds(999));
        await Task.Delay(50);
        Assert.Equal(1, rig.Attempts);
        rig.Time.Advance(TimeSpan.FromMilliseconds(1));
        await Wait.Until(() => rig.Attempts == 2, "retry after 1 s");

        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Offline, "offline again");
        rig.Time.Advance(TimeSpan.FromMilliseconds(1999));
        await Task.Delay(50);
        Assert.Equal(2, rig.Attempts);
        rig.Time.Advance(TimeSpan.FromMilliseconds(1));
        await Wait.Until(() => rig.Attempts == 3, "retry after 2 s");

        // A good session resets the backoff; a drop then retries after 1 s.
        rig.Current.Board(Hello(true));
        rig.Current.Board("""{"t":"auth_ok"}""");
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Connected, "connected");
        rig.Current.Drop();
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Offline, "dropped");
        Assert.True(rig.Current.Disposed);
        rig.Time.Advance(TimeSpan.FromSeconds(1));
        await Wait.Until(() => rig.Attempts == 4, "reconnect after drop");
    }

    [Fact]
    public async Task Unauthorized_ClearsKey_AndRequestsPairing()
    {
        await using var rig = new Rig(StoredKey);
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Hello(true));
        await Wait.Until(() => rig.Current.SentTypes().Contains("auth"), "auth");
        rig.Current.Board("""{"t":"error","code":"unauthorized"}""");
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.NeedsPairing, "needs pairing");
        Assert.Null(rig.Keys.Key);
        await Wait.Until(() => rig.Current.SentTypes().Contains("pair_request"), "pair_request");
    }

    [Fact]
    public async Task TryLater_IsReported_NotRetried()
    {
        await using var rig = new Rig(key: null);
        string? notice = null;
        rig.Conn.Notice += n => notice = n;
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Hello(false));
        await Wait.Until(() => rig.Current.SentTypes().Contains("pair_request"), "pair_request");
        rig.Current.Board("""{"t":"error","code":"try_later"}""");
        await Wait.Until(() => notice is not null, "notice");
        await Task.Delay(50);
        Assert.Single(rig.Current.SentTypes(), "pair_request");
    }

    [Fact]
    public async Task Commands_AreRaised_OnlyWhenConnected()
    {
        await using var rig = new Rig(StoredKey);
        var got = new List<Command>();
        rig.Conn.CommandReceived += c => got.Add(c);
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Hello(true));
        rig.Current.Board("""{"t":"cmd","cmd":"media.next"}""");  // before auth_ok: ignored
        rig.Current.Board("""{"t":"auth_ok"}""");
        rig.Current.Board("""{"t":"cmd","cmd":"app.launch","slot":1}""");
        await Wait.Until(() => got.Count == 1, "command");
        Assert.Equal("app.launch", got[0].Cmd);
    }

    [Fact]
    public async Task Send_WhenNotConnected_IsDropped()
    {
        await using var rig = new Rig(StoredKey);
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        Assert.False(await rig.Conn.SendAsync(MediaInfo.Nothing));
        Assert.Empty(rig.Current.SentTypes());
    }
}

public class DiscoveryTests
{
    [Theory]
    [InlineData("192.0.2.10", "192.0.2.10", 81)]
    [InlineData("192.0.2.10:8081", "192.0.2.10", 8081)]
    [InlineData("buddy.lan", "buddy.lan", 81)]
    public void SplitHostPort_DefaultsToCompanionPort(string input, string host, int port) =>
        Assert.Equal((host, port), Discovery.SplitHostPort(input));
}

public class ReconnectTests
{
    [Fact]
    public async Task Reconnect_DropsSession_AndConnectsAgainWithoutBackoff()
    {
        var rig = await Rig.ConnectedAsync();
        await using var _ = rig;
        var first = rig.Current;

        rig.Conn.Reconnect();

        await Wait.Until(() => rig.Attempts == 2 && rig.Current.Connected, "second connect");
        Assert.True(first.Disposed);
    }

    [Fact]
    public async Task Unpair_ClearsKey_AndRequestsPairing()
    {
        var rig = await Rig.ConnectedAsync();
        await using var _ = rig;

        rig.Conn.Unpair();

        Assert.Null(rig.Keys.Key);
        await Wait.Until(() => rig.Attempts == 2 && rig.Current.Connected, "second connect");
        rig.Current.Board(Rig.Hello(true));
        await Wait.Until(() => rig.Current.SentTypes().Contains("pair_request"), "pair_request");
        Assert.Equal(ConnectionStatus.NeedsPairing, rig.Conn.Status);
    }
}
