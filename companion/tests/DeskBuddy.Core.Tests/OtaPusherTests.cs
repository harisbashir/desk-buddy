using System.Security.Cryptography;
using DeskBuddy.Core;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core.Tests;

public class OtaPusherTests
{
    static readonly byte[] Image = Enumerable.Range(0, 10_000).Select(i => (byte)(i * 7)).ToArray();

    /// <summary>Acks begin and every chunk like the firmware does; answers ota_end with ota_done.</summary>
    static void ActLikeBoard(FakeTransport t, Func<int, bool>? ackChunk = null)
    {
        int chunks = 0;
        t.TextSent += json =>
        {
            if (json.Contains("\"ota_begin\"")) t.Board("""{"t":"ota_progress","pct":0}""");
            if (json.Contains("\"ota_end\"")) t.Board("""{"t":"ota_done"}""");
        };
        t.BinarySent += frame =>
        {
            if (frame[0] != 0x03) return;
            if (ackChunk?.Invoke(++chunks) ?? true) t.Board("""{"t":"ota_progress","pct":50}""");
        };
    }

    static async Task Reboot(Rig rig, string fw = "0.2.0")
    {
        rig.Current.Drop();
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Offline, "offline");
        await Wait.Until(() => { rig.Time.Advance(TimeSpan.FromSeconds(1)); return rig.Attempts == 2 && rig.Current.Connected; }, "reconnect");
        rig.Current.Board(Rig.Hello(true).Replace("\"0.1.0\"", $"\"{fw}\""));
        rig.Current.Board("""{"t":"auth_ok"}""");
    }

    [Fact]
    public async Task Ota_SendsBeginChunksEnd_InOrder()
    {
        await using var rig = await Rig.ConnectedAsync();
        var t = rig.Current;
        ActLikeBoard(t);
        var pcts = new List<int>();
        var push = new OtaPusher(rig.Time).PushAsync(rig.Conn, new MemoryStream(Image), new SyncProgress(pcts), CancellationToken.None, "0.2.0");

        await Wait.Until(() => t.SentTypes().Contains("ota_end"), "ota_end");
        var begin = t.LastSent("ota_begin");
        Assert.Equal(10_000u, begin.GetProperty("size").GetUInt32());
        Assert.Equal(Convert.ToHexString(SHA256.HashData(Image)).ToLowerInvariant(), begin.GetProperty("sha256").GetString());
        var chunks = t.SentBinary.Where(f => f[0] == 0x03).ToList();
        Assert.Equal(new uint[] { 0, 4096, 8192 }, chunks.Select(f => BitConverter.ToUInt32(f, 1)));
        Assert.Equal(Image, chunks.SelectMany(f => f.Skip(5)).ToArray());
        Assert.Equal(new[] { "ota_begin", "ota_end" }, t.SentTypes().Where(s => s.StartsWith("ota")));

        await Reboot(rig);
        Assert.Equal(OtaResult.Ok, await push);
        Assert.Equal(100, pcts[^1]);
    }

    [Fact]
    public async Task Ota_LostAck_ResendsSameChunk()
    {
        await using var rig = await Rig.ConnectedAsync();
        var t = rig.Current;
        ActLikeBoard(t, n => n != 2);  // the board never answers the first copy of chunk 2
        var push = new OtaPusher(rig.Time).PushAsync(rig.Conn, new MemoryStream(Image), null, CancellationToken.None);
        await Wait.Until(() => { rig.Time.Advance(TimeSpan.FromMilliseconds(500)); return t.SentTypes().Contains("ota_end"); }, "ota_end");
        var offsets = t.SentBinary.Where(f => f[0] == 0x03).Select(f => BitConverter.ToUInt32(f, 1)).ToArray();
        Assert.Equal(new uint[] { 0, 4096, 4096, 8192 }, offsets);
        await Reboot(rig);
        Assert.Equal(OtaResult.Ok, await push);
    }

    [Fact]
    public async Task Ota_DisconnectMidway_ReturnsInterrupted()
    {
        await using var rig = await Rig.ConnectedAsync();
        var t = rig.Current;
        ActLikeBoard(t, n => { if (n == 2) { t.Drop(); return false; } return true; });
        var result = await new OtaPusher(rig.Time).PushAsync(rig.Conn, new MemoryStream(Image), null, CancellationToken.None);
        Assert.Equal(OtaResult.Interrupted, result);
        Assert.DoesNotContain("ota_end", t.SentTypes());
    }

    [Fact]
    public async Task Ota_NoAcksAtAll_GivesUpAsInterrupted()
    {
        await using var rig = await Rig.ConnectedAsync();
        var t = rig.Current;
        ActLikeBoard(t, _ => false);
        var push = new OtaPusher(rig.Time).PushAsync(rig.Conn, new MemoryStream(Image), null, CancellationToken.None);
        await Wait.Until(() => { rig.Time.Advance(TimeSpan.FromMilliseconds(500)); return push.IsCompleted; }, "give up");
        Assert.Equal(OtaResult.Interrupted, await push);
        Assert.Equal(OtaPusher.MaxTries, t.SentBinary.Count(f => f[0] == 0x03));
    }

    [Fact]
    public async Task Ota_BoardRejects_ReturnsRejected()
    {
        await using var rig = await Rig.ConnectedAsync();
        var t = rig.Current;
        t.TextSent += json =>
        {
            if (json.Contains("\"ota_begin\"")) t.Board("""{"t":"ota_progress","pct":0}""");
            if (json.Contains("\"ota_end\"")) t.Board("""{"t":"error","code":"bad_message"}""");  // SHA-256 mismatch
        };
        t.BinarySent += _ => t.Board("""{"t":"ota_progress","pct":50}""");
        var result = await new OtaPusher(rig.Time).PushAsync(rig.Conn, new MemoryStream(Image), null, CancellationToken.None);
        Assert.Equal(OtaResult.Rejected, result);
    }

    [Fact]
    public async Task Ota_BadMessageDuringChunks_ReturnsRejected()
    {
        await using var rig = await Rig.ConnectedAsync();
        var t = rig.Current;
        t.TextSent += json => { if (json.Contains("\"ota_begin\"")) t.Board("""{"t":"ota_progress","pct":0}"""); };
        t.BinarySent += _ => t.Board("""{"t":"error","code":"bad_message"}""");
        var result = await new OtaPusher(rig.Time).PushAsync(rig.Conn, new MemoryStream(Image), null, CancellationToken.None);
        Assert.Equal(OtaResult.Rejected, result);
        Assert.DoesNotContain("ota_end", t.SentTypes());
    }

    [Fact]
    public async Task Ota_BoardComesBackOnOldVersion_ReturnsRejected()
    {
        await using var rig = await Rig.ConnectedAsync();
        ActLikeBoard(rig.Current);
        var push = new OtaPusher(rig.Time).PushAsync(rig.Conn, new MemoryStream(Image), null, CancellationToken.None, "0.2.0");
        await Wait.Until(() => rig.Current.SentTypes().Contains("ota_end"), "ota_end");
        await Reboot(rig, fw: "0.1.0");
        Assert.Equal(OtaResult.Rejected, await push);
    }

    [Fact]
    public async Task Ota_NeverComesBack_ReturnsTimeout()
    {
        await using var rig = await Rig.ConnectedAsync();
        ActLikeBoard(rig.Current);
        var push = new OtaPusher(rig.Time).PushAsync(rig.Conn, new MemoryStream(Image), null, CancellationToken.None);
        await Wait.Until(() => rig.Current.SentTypes().Contains("ota_end"), "ota_end");
        rig.Next.Enqueue(new FakeTransport { FailConnect = true });
        for (int i = 0; i < 10; i++) rig.Next.Enqueue(new FakeTransport { FailConnect = true });
        rig.Current.Drop();
        await Wait.Until(() => { rig.Time.Advance(TimeSpan.FromSeconds(5)); return push.IsCompleted; }, "timeout");
        Assert.Equal(OtaResult.Timeout, await push);
    }

    [Fact]
    public async Task Ota_OverUsb_IsRefused()
    {
        var rig = new Rig(Rig.StoredKey);
        await using var _ = rig;
        rig.Next.Enqueue(new FakeTransport { SupportsBinary = false });
        rig.Start();
        await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
        rig.Current.Board(Rig.Hello(true));
        rig.Current.Board("""{"t":"auth_ok"}""");
        await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Connected, "connected");
        var result = await new OtaPusher(rig.Time).PushAsync(rig.Conn, new MemoryStream(Image), null, CancellationToken.None);
        Assert.Equal(OtaResult.NeedsWifi, result);
        Assert.Empty(rig.Current.SentTypes().Where(s => s.StartsWith("ota")));
    }

    sealed class SyncProgress(List<int> into) : IProgress<int>
    {
        public void Report(int value) { lock (into) into.Add(value); }
    }
}
