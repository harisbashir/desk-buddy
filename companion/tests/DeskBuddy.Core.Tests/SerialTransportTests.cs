using System.Text;
using System.Text.Json;
using System.Threading.Channels;
using DeskBuddy.Core;

namespace DeskBuddy.Core.Tests;

public class SerialTransportTests
{
    static readonly TimeSpan Fast = TimeSpan.FromMilliseconds(200);

    /// <summary>The board's end of the USB cable: reads the companion's lines and writes replies.</summary>
    sealed class Board
    {
        public readonly Channel<string> Lines = Channel.CreateUnbounded<string>();
        readonly Pipe _toCompanion;
        public Board(Pipe toBoard, Pipe toCompanion)
        {
            _toCompanion = toCompanion;
            _ = Task.Run(async () =>
            {
                using var r = new StreamReader(toBoard.Reader);
                while (await r.ReadLineAsync() is { } l) Lines.Writer.TryWrite(l);
                Lines.Writer.TryComplete();
            });
        }
        public void Say(string line) => _toCompanion.Write(Encoding.UTF8.GetBytes(line + "\n"));
        public async Task<string> NextAsync()
        {
            using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(5));
            return await Lines.Reader.ReadAsync(cts.Token);
        }
        public async Task<string> NextNonKickAsync()
        {
            while (true) { var l = await NextAsync(); if (!l.StartsWith("{\"t\":\"hello\"")) return l; }
        }
    }

    /// <summary>A one-way byte pipe exposed as a blocking read stream.</summary>
    sealed class Pipe
    {
        readonly Channel<byte[]> _ch = Channel.CreateUnbounded<byte[]>();
        public void Write(byte[] b) => _ch.Writer.TryWrite(b);
        public void Close() => _ch.Writer.TryComplete();
        public Stream Reader => new ReadStream(_ch.Reader);

        sealed class ReadStream(ChannelReader<byte[]> r) : Stream
        {
            byte[] _cur = Array.Empty<byte>();
            int _pos;
            public override async ValueTask<int> ReadAsync(Memory<byte> buffer, CancellationToken ct = default)
            {
                if (_pos == _cur.Length)
                {
                    if (!await r.WaitToReadAsync(ct)) return 0;
                    _cur = await r.ReadAsync(ct); _pos = 0;
                }
                var n = Math.Min(buffer.Length, _cur.Length - _pos);
                _cur.AsMemory(_pos, n).CopyTo(buffer);
                _pos += n;
                return n;
            }
            public override int Read(byte[] buffer, int offset, int count) => ReadAsync(buffer.AsMemory(offset, count)).AsTask().GetAwaiter().GetResult();
            public override bool CanRead => true; public override bool CanSeek => false; public override bool CanWrite => false;
            public override long Length => throw new NotSupportedException();
            public override long Position { get => throw new NotSupportedException(); set => throw new NotSupportedException(); }
            public override void Flush() { }
            public override long Seek(long o, SeekOrigin s) => throw new NotSupportedException();
            public override void SetLength(long v) => throw new NotSupportedException();
            public override void Write(byte[] b, int o, int c) => throw new NotSupportedException();
        }
    }

    /// <summary>Companion side: reads from one pipe, writes to the other.</summary>
    sealed class Duplex(Stream read, Pipe write) : Stream
    {
        public override ValueTask<int> ReadAsync(Memory<byte> b, CancellationToken ct = default) => read.ReadAsync(b, ct);
        public override int Read(byte[] b, int o, int c) => read.Read(b, o, c);
        public override void Write(byte[] b, int o, int c) => write.Write(b.AsSpan(o, c).ToArray());
        public override ValueTask WriteAsync(ReadOnlyMemory<byte> b, CancellationToken ct = default) { write.Write(b.ToArray()); return ValueTask.CompletedTask; }
        public override bool CanRead => true; public override bool CanSeek => false; public override bool CanWrite => true;
        public override long Length => throw new NotSupportedException();
        public override long Position { get => throw new NotSupportedException(); set => throw new NotSupportedException(); }
        public override void Flush() { }
        public override long Seek(long o, SeekOrigin s) => throw new NotSupportedException();
        public override void SetLength(long v) => throw new NotSupportedException();
        protected override void Dispose(bool disposing) { write.Close(); base.Dispose(disposing); }
    }

    static (SerialTransport t, Board board) Rig(TimeSpan? helloTimeout = null)
    {
        var toBoard = new Pipe();
        var toCompanion = new Pipe();
        var board = new Board(toBoard, toCompanion);
        var t = new SerialTransport(new Duplex(toCompanion.Reader, toBoard), ackTimeout: Fast, helloTimeout: helloTimeout ?? TimeSpan.FromSeconds(5));
        return (t, board);
    }

    static async Task<(SerialTransport, Board)> ConnectedAsync()
    {
        var (t, board) = Rig();
        var connect = t.ConnectAsync(CancellationToken.None);
        await board.NextAsync();  // the kick
        board.Say("{\"t\":\"hello\",\"v\":1,\"nonce\":\"ab\"}");
        await connect;
        return (t, board);
    }

    static async Task<List<string>> ReadAllAsync(SerialTransport t, int count)
    {
        var got = new List<string>();
        using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(5));
        await foreach (var m in t.ReadAsync(cts.Token))
        {
            got.Add(m.Text!);
            if (got.Count == count) break;
        }
        return got;
    }

    [Fact]
    public void CarriesBinaryFrames() => Assert.True(Rig().t.SupportsBinary);

    [Fact]
    public async Task Connect_WaitsForHello_AndIgnoresWhatCameBefore()
    {
        var (t, board) = Rig();
        var connect = t.ConnectAsync(CancellationToken.None);
        await board.NextAsync();
        board.Say("{\"t\":\"error\",\"code\":\"busy\"}");  // a Wi-Fi session was still closing
        board.Say("I (1234) boot: log line");
        Assert.False(connect.IsCompleted);
        board.Say("{\"t\":\"hello\",\"v\":1}");
        await connect;
        board.Say("{\"t\":\"auth_ok\"}");
        Assert.Equal(new[] { "{\"t\":\"hello\",\"v\":1}", "{\"t\":\"auth_ok\"}" }, await ReadAllAsync(t, 2));
    }

    [Fact]
    public async Task Connect_FailsWhenTheBoardNeverAnswers()
    {
        var (t, _) = Rig(helloTimeout: TimeSpan.FromMilliseconds(300));
        await Assert.ThrowsAsync<IOException>(() => t.ConnectAsync(CancellationToken.None));
    }

    [Fact]
    public async Task SendBinary_SendsBase64Chunks_OneAckAtATime()
    {
        var (t, board) = await ConnectedAsync();
        var frame = Enumerable.Range(0, 5000).Select(i => (byte)(i * 7)).ToArray();
        var send = t.SendBinaryAsync(frame);
        var rebuilt = new List<byte>();
        int chunks = 0;
        while (rebuilt.Count < frame.Length)
        {
            var line = await board.NextNonKickAsync();
            Assert.StartsWith("{\"t\":\"bin\",\"off\":", line);  // the board's parser wants this field order
            using var doc = JsonDocument.Parse(line);
            Assert.Equal(rebuilt.Count, doc.RootElement.GetProperty("off").GetInt32());
            Assert.Equal(frame.Length, doc.RootElement.GetProperty("len").GetInt32());
            var d = Convert.FromBase64String(doc.RootElement.GetProperty("d").GetString()!);
            Assert.True(d.Length <= SerialTransport.ChunkBytes);
            rebuilt.AddRange(d);
            chunks++;
            Assert.False(send.IsCompleted);
            board.Say($"{{\"t\":\"bin_ok\",\"off\":{rebuilt.Count}}}");
        }
        await send;
        Assert.Equal(frame, rebuilt.ToArray());
        Assert.Equal(3, chunks);
        Assert.True(SerialTransport.ChunkBytes * 4 / 3 + 64 < 4096);  // fits the board's line limit
    }

    [Fact]
    public async Task Read_HidesChunkAcks()
    {
        var (t, board) = await ConnectedAsync();
        var send = t.SendBinaryAsync(new byte[] { 1, 2, 3 });
        await board.NextNonKickAsync();
        board.Say("{\"t\":\"bin_ok\",\"off\":3}");
        board.Say("{\"t\":\"state\"}");
        await send;
        Assert.Equal(new[] { "{\"t\":\"hello\",\"v\":1,\"nonce\":\"ab\"}", "{\"t\":\"state\"}" }, await ReadAllAsync(t, 2));
    }

    [Fact]
    public async Task SendBinary_ResendsAChunkWhoseAckWasLost()
    {
        var (t, board) = await ConnectedAsync();
        var send = t.SendBinaryAsync(new byte[] { 9, 8, 7 });
        var first = await board.NextNonKickAsync();
        var again = await board.NextNonKickAsync();  // no ack: same chunk again
        Assert.Equal(first, again);
        board.Say("{\"t\":\"bin_ok\",\"off\":3}");
        await send;
    }

    [Fact]
    public async Task SendBinary_GivesUpAfterRepeatedSilence()
    {
        var (t, _) = await ConnectedAsync();
        await Assert.ThrowsAsync<IOException>(() => t.SendBinaryAsync(new byte[] { 1 }));
    }

    [Fact]
    public async Task SendBinary_FailsAtOnceWhenTheBoardRejectsAChunk()
    {
        var (t, board) = await ConnectedAsync();
        var send = t.SendBinaryAsync(new byte[] { 1, 2 });
        await board.NextNonKickAsync();
        board.Say("{\"t\":\"error\",\"code\":\"bad_message\"}");
        await Assert.ThrowsAsync<IOException>(() => send);
        Assert.Contains("{\"t\":\"error\",\"code\":\"bad_message\"}", await ReadAllAsync(t, 2));  // still reported upward
    }
}
