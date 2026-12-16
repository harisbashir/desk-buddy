using DeskBuddy.Core.Bambu;
using System.Security.Cryptography;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core;

/// <summary>
/// Feeds the board (stats once a second, now playing, album art, launcher buttons, settings) and carries
/// out its commands.
/// </summary>
public sealed class Engine
{
    static readonly TimeSpan StatsInterval = TimeSpan.FromSeconds(1);

    readonly BoardConnection _conn;
    readonly IStatsSource _stats;
    readonly IMediaSource _media;
    readonly ILauncher _launcher;
    readonly Config _config;
    readonly TimeProvider _time;
    readonly IBambuSource? _bambu;
    readonly SemaphoreSlim _mediaLock = new(1, 1);
    uint _artSentId;  // art id the board holds this session; 0 = none
    (MediaInfo Info, byte[]? Art)? _latest;  // what to send next; read under _mediaLock so the newest always wins

    public Engine(BoardConnection conn, IStatsSource stats, IMediaSource media, ILauncher launcher, Config config, TimeProvider time,
        IBambuSource? bambu = null)
    {
        _conn = conn;
        _stats = stats;
        _media = media;
        _launcher = launcher;
        _config = config;
        _bambu = bambu;
        _time = time;
    }

    /// <summary>Something to tell the person, e.g. a launcher target that no longer exists.</summary>
    public event Action<string>? Notice;

    /// <summary>Stops sending stats (tray "Pause Updates"). Commands from the board still work.</summary>
    public bool Paused { get; set; }

    public async Task RunAsync(CancellationToken ct)
    {
        _conn.StatusChanged += OnStatus;
        _conn.CommandReceived += OnCommand;
        _media.Changed += OnMedia;
        if (_bambu is not null) _bambu.Changed += OnBambu;
        try { await StatsLoopAsync(ct).ConfigureAwait(false); }
        finally
        {
            _conn.StatusChanged -= OnStatus;
            _conn.CommandReceived -= OnCommand;
            _media.Changed -= OnMedia;
            if (_bambu is not null) _bambu.Changed -= OnBambu;
        }
    }

    async Task StatsLoopAsync(CancellationToken ct)
    {
        if (_conn.Status == ConnectionStatus.Connected) _ = SendSessionAsync();
        while (!ct.IsCancellationRequested)
        {
            try { await Task.Delay(StatsInterval, _time, ct).ConfigureAwait(false); }
            catch (OperationCanceledException) { return; }
            if (_conn.Status != ConnectionStatus.Connected || Paused) continue;
            PcStats s;
            try { s = _stats.Read(); }
            catch (Exception) { continue; }  // a sensor hiccup skips one tick
            await _conn.SendAsync(s).ConfigureAwait(false);
        }
    }

    void OnStatus(ConnectionStatus s)
    {
        if (s == ConnectionStatus.Connected) _ = SendSessionAsync();
    }

    /// <summary>Everything a freshly connected board needs: buttons, settings, now playing.</summary>
    async Task SendSessionAsync()
    {
        await SettingsChangedAsync().ConfigureAwait(false);
        await SendMediaAsync(fresh: true).ConfigureAwait(false);
        if (_bambu is not null) OnBambu(_bambu.Current);
    }

    void OnBambu(BambuStatus s)
    {
        if (_conn.Status == ConnectionStatus.Connected) _ = SendQuietlyAsync(s);
    }

    async Task SendQuietlyAsync(object msg)
    {
        try { await _conn.SendAsync(msg).ConfigureAwait(false); }
        catch (Exception) { /* a dropped link resends on reconnect */ }
    }

    /// <summary>Resends launcher buttons and board settings; call after the settings window saves.</summary>
    public async Task SettingsChangedAsync()
    {
        try
        {
            await SendAppsAsync().ConfigureAwait(false);
            await _conn.SendAsync(new BoardConfig(_config.MoonrakerUrl, _config.MoonrakerKey,
                _config.Brightness, _config.IdleDimS)).ConfigureAwait(false);
        }
        catch (Exception) { /* a dropped link resends on reconnect */ }
    }

    async Task SendAppsAsync()
    {
        var apps = _config.Apps.Take(Config.MaxApps).ToList();
        var slots = new List<AppSlot>(apps.Count);
        for (int i = 0; i < apps.Count; i++)
        {
            uint iconId = 0;
            byte[]? rgba = null;
            try { rgba = _launcher.IconRgba48(apps[i]); }
            catch (Exception) { }
            if (rgba is { Length: Frames.IconSize * Frames.IconSize * 4 })
            {
                var id = ContentId(rgba);
                if (await _conn.SendFrameAsync(Frames.Icon(id, Rgb565.FromRgba(rgba, Frames.IconSize, Frames.IconSize))).ConfigureAwait(false))
                    iconId = id;
            }
            slots.Add(new AppSlot((byte)i, apps[i].Name, iconId));
        }
        await _conn.SendAsync(new AppsMessage(slots)).ConfigureAwait(false);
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
                var id = ContentId(art);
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

    /// <summary>Stable, non-zero id from an image's content, so an unchanged image is never resent.</summary>
    static uint ContentId(byte[] rgba)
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
                case "app.launch": Launch(c.Slot); break;
            }
        }
        catch (Exception) { /* the media app went away: nothing to control */ }
    }

    void Launch(int? slot)
    {
        var apps = _config.Apps;
        if (slot is not { } i || i < 0 || i >= Math.Min(apps.Count, Config.MaxApps)) return;
        var app = apps[i];
        var result = _launcher.Launch(app);
        if (result == LaunchResult.NotFound) Notice?.Invoke($"Couldn't open {app.Name}: {app.Target} wasn't found. Check it in Settings.");
        else if (result == LaunchResult.Failed) Notice?.Invoke($"Couldn't open {app.Name}.");
    }
}
