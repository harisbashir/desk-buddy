using System.Security.Cryptography;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core;

/// <summary>Feeds the board (stats once a second, now playing, album art) and carries out its commands.</summary>
public sealed class Engine
{
    static readonly TimeSpan StatsInterval = TimeSpan.FromSeconds(1);

    readonly BoardConnection _conn;
    readonly IStatsSource _stats;
    readonly IMediaSource _media;
    readonly Config _config;
    readonly TimeProvider _time;
    readonly SemaphoreSlim _mediaLock = new(1, 1);
    uint _artSentId;  // art id the board holds this session; 0 = none
    (MediaInfo Info, byte[]? Art)? _latest;  // what to send next; read under _mediaLock so the newest always wins

    public Engine(BoardConnection conn, IStatsSource stats, IMediaSource media, Config config, TimeProvider time)
    {
        _conn = conn;
        _stats = stats;
        _media = media;
        _config = config;
        _time = time;
    }

    public async Task RunAsync(CancellationToken ct)
    {
        _conn.StatusChanged += OnStatus;
        _conn.CommandReceived += OnCommand;
        _media.Changed += OnMedia;
        try { await StatsLoopAsync(ct).ConfigureAwait(false); }
        finally
        {
            _conn.StatusChanged -= OnStatus;
            _conn.CommandReceived -= OnCommand;
            _media.Changed -= OnMedia;
        }
    }

    async Task StatsLoopAsync(CancellationToken ct)
    {
        if (_conn.Status == ConnectionStatus.Connected) _ = SendMediaAsync(fresh: true);
        while (!ct.IsCancellationRequested)
        {
            try { await Task.Delay(StatsInterval, _time, ct).ConfigureAwait(false); }
            catch (OperationCanceledException) { return; }
            if (_conn.Status != ConnectionStatus.Connected) continue;
            PcStats s;
            try { s = _stats.Read(); }
            catch (Exception) { continue; }  // a sensor hiccup skips one tick
            await _conn.SendAsync(s).ConfigureAwait(false);
        }
    }

    void OnStatus(ConnectionStatus s)
    {
        if (s == ConnectionStatus.Connected) _ = SendMediaAsync(fresh: true);
    }

    void OnMedia(MediaInfo info, byte[]? art)
    {
        lock (_mediaLock) _latest = (info, art);
        _ = SendMediaAsync(fresh: false);
    }

    /// <summary>Sends now-playing; the art frame goes first, and only when the board doesn't hold it yet.</summary>
    async Task SendMediaAsync(bool fresh)
    {
        await _mediaLock.WaitAsync().ConfigureAwait(false);
        try
        {
            if (fresh) _artSentId = 0;
            MediaInfo info;
            byte[]? art;
            lock (_mediaLock) (info, art) = _latest ?? (_media.Current, _media.CurrentArt);
            uint artId = 0;
            if (art is { Length: Frames.ArtSize * Frames.ArtSize * 4 })
            {
                var id = ArtId(art);
                if (id == _artSentId || await _conn.SendFrameAsync(Frames.Art(id, Rgb565.FromRgba(art, Frames.ArtSize, Frames.ArtSize))).ConfigureAwait(false))
                {
                    _artSentId = id;
                    artId = id;
                }
            }
            await _conn.SendAsync(info with { ArtId = artId }).ConfigureAwait(false);
        }
        catch (Exception) { /* a dropped link resends on reconnect */ }
        finally { _mediaLock.Release(); }
    }

    /// <summary>Stable, non-zero id from the art's content, so unchanged art is never resent.</summary>
    static uint ArtId(byte[] rgba)
    {
        var id = BitConverter.ToUInt32(SHA256.HashData(rgba), 0);
        return id == 0 ? 1 : id;
    }

    void OnCommand(Command c) => _ = HandleCommandAsync(c);

    async Task HandleCommandAsync(Command c)
    {
        try
        {
            switch (c.Cmd)
            {
                case "media.playpause": await _media.PlayPauseAsync().ConfigureAwait(false); break;
                case "media.next": await _media.NextAsync().ConfigureAwait(false); break;
                case "media.prev": await _media.PreviousAsync().ConfigureAwait(false); break;
                case "media.volume": await _media.SetVolumeAsync((byte)Math.Clamp(c.Value ?? 0, 0, 100)).ConfigureAwait(false); break;
            }
        }
        catch (Exception) { /* the media app went away: nothing to control */ }
    }
}
