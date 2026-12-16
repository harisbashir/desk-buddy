using DeskBuddy.Core;
using DeskBuddy.Protocol;
using NAudio.CoreAudioApi;
using NAudio.CoreAudioApi.Interfaces;
using Windows.Graphics.Imaging;
using Windows.Media.Control;
using Windows.Storage.Streams;

namespace DeskBuddy.Companion.Windows;

/// <summary>
/// Now playing from Windows media sessions (SMTC): Spotify's session when it has one, else whatever
/// Windows considers current. Volume is the default playback device's master volume.
/// </summary>
public sealed class SmtcMediaSource : IMediaSource, IDisposable
{
    const int Side = Frames.ArtSize;

    readonly SemaphoreSlim _refresh = new(1, 1);
    readonly MMDeviceEnumerator _devices = new();
    GlobalSystemMediaTransportControlsSessionManager? _manager;
    GlobalSystemMediaTransportControlsSession? _session;
    MMDevice? _speaker;
    DeviceWatcher? _watcher;
    string? _artKey;  // title|artist|app the cached art belongs to

    public event Action<MediaInfo, byte[]?>? Changed;
    public MediaInfo Current { get; private set; } = MediaInfo.Nothing;
    public byte[]? CurrentArt { get; private set; }

    public static async Task<SmtcMediaSource> CreateAsync()
    {
        var src = new SmtcMediaSource();
        src._manager = await GlobalSystemMediaTransportControlsSessionManager.RequestAsync();
        src._manager.SessionsChanged += (_, _) => src.Reselect();
        src._manager.CurrentSessionChanged += (_, _) => src.Reselect();
        src.AttachSpeaker();
        src._watcher = new DeviceWatcher(src);
        try { src._devices.RegisterEndpointNotificationCallback(src._watcher); }
        catch (Exception) { src._watcher = null; }
        src.Reselect();
        return src;
    }

    /// <summary>Follows the default playback device, so volume tracks it after an output switch.</summary>
    void AttachSpeaker()
    {
        lock (_devices)
        {
            if (_speaker is not null)
            {
                try { _speaker.AudioEndpointVolume.OnVolumeNotification -= OnVolume; } catch (Exception) { }
                _speaker.Dispose();
                _speaker = null;
            }
            try
            {
                _speaker = _devices.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia);
                _speaker.AudioEndpointVolume.OnVolumeNotification += OnVolume;
            }
            catch (Exception) { _speaker = null; }  // no playback device
        }
    }

    void OnVolume(AudioVolumeNotificationData n) => _ = RefreshAsync();

    /// <summary>Windows calls this on its own thread and forbids audio calls from inside it, so the work is posted.</summary>
    sealed class DeviceWatcher(SmtcMediaSource owner) : IMMNotificationClient
    {
        public void OnDefaultDeviceChanged(DataFlow flow, Role role, string defaultDeviceId)
        {
            if (flow == DataFlow.Render && role == Role.Multimedia)
                _ = Task.Run(() => { owner.AttachSpeaker(); _ = owner.RefreshAsync(); });
        }
        public void OnDeviceStateChanged(string deviceId, DeviceState newState) { }
        public void OnDeviceAdded(string pwstrDeviceId) { }
        public void OnDeviceRemoved(string deviceId) { }
        public void OnPropertyValueChanged(string pwstrDeviceId, PropertyKey key) { }
    }

    void Reselect()
    {
        var sessions = _manager?.GetSessions() ?? [];
        var pick = sessions.FirstOrDefault(s => s.SourceAppUserModelId.Contains("Spotify", StringComparison.OrdinalIgnoreCase))
                   ?? _manager?.GetCurrentSession();
        if (!ReferenceEquals(pick, _session))
        {
            if (_session is not null)
            {
                _session.MediaPropertiesChanged -= OnSessionChanged;
                _session.PlaybackInfoChanged -= OnSessionChanged;
                _session.TimelinePropertiesChanged -= OnSessionChanged;
            }
            _session = pick;
            if (_session is not null)
            {
                _session.MediaPropertiesChanged += OnSessionChanged;
                _session.PlaybackInfoChanged += OnSessionChanged;
                _session.TimelinePropertiesChanged += OnSessionChanged;
            }
        }
        _ = RefreshAsync();
    }

    void OnSessionChanged(GlobalSystemMediaTransportControlsSession s, object e) => _ = RefreshAsync();

    async Task RefreshAsync()
    {
        await _refresh.WaitAsync().ConfigureAwait(false);
        try
        {
            var volume = Volume();
            var s = _session;
            if (s is null)
            {
                Publish(MediaInfo.Nothing with { Volume = volume }, null);
                return;
            }
            var props = await s.TryGetMediaPropertiesAsync();
            var playback = s.GetPlaybackInfo();
            var timeline = s.GetTimelineProperties();
            var app = AppName(s.SourceAppUserModelId);
            var duration = timeline.EndTime - timeline.StartTime;
            var info = new MediaInfo(props?.Title ?? "", props?.Artist ?? "", app,
                playback.PlaybackStatus == GlobalSystemMediaTransportControlsSessionPlaybackStatus.Playing,
                (int)Math.Max(0, (timeline.Position - timeline.StartTime).TotalSeconds), (int)Math.Max(0, duration.TotalSeconds),
                volume, 0);

            var key = $"{info.Title}|{info.Artist}|{app}";
            var art = CurrentArt;
            if (key != _artKey)
            {
                art = props?.Thumbnail is { } thumb ? await DecodeArtAsync(thumb) : null;
                _artKey = key;
            }
            Publish(info, art);
        }
        catch (Exception)
        {
            // The session closed between the event and the read; the next event refreshes.
        }
        finally { _refresh.Release(); }
    }

    void Publish(MediaInfo info, byte[]? art)
    {
        if (info == Current && ReferenceEquals(art, CurrentArt)) return;
        Current = info;
        CurrentArt = art;
        Changed?.Invoke(info, art);
    }

    byte Volume()
    {
        lock (_devices)
        {
            try { return (byte)Math.Round((_speaker?.AudioEndpointVolume.MasterVolumeLevelScalar ?? 0) * 100); }
            catch (Exception) { return 0; }
        }
    }

    /// <summary>Album art scaled so its short side is 96 px, centre-cropped to 96×96, as RGBA.</summary>
    static async Task<byte[]?> DecodeArtAsync(IRandomAccessStreamReference thumb)
    {
        try
        {
            using var stream = await thumb.OpenReadAsync();
            var decoder = await BitmapDecoder.CreateAsync(stream);
            double scale = (double)Side / Math.Min(decoder.PixelWidth, decoder.PixelHeight);
            uint w = (uint)Math.Max(Side, Math.Round(decoder.PixelWidth * scale));
            uint h = (uint)Math.Max(Side, Math.Round(decoder.PixelHeight * scale));
            var transform = new BitmapTransform
            {
                ScaledWidth = w,
                ScaledHeight = h,
                InterpolationMode = BitmapInterpolationMode.Fant,
                Bounds = new BitmapBounds { X = (w - Side) / 2, Y = (h - Side) / 2, Width = Side, Height = Side },
            };
            var pixels = await decoder.GetPixelDataAsync(BitmapPixelFormat.Rgba8, BitmapAlphaMode.Straight, transform,
                ExifOrientationMode.RespectExifOrientation, ColorManagementMode.DoNotColorManage);
            var rgba = pixels.DetachPixelData();
            return rgba.Length == Side * Side * 4 ? rgba : null;
        }
        catch (Exception) { return null; }
    }

    /// <summary>"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify" → "Spotify"; "chrome.exe" → "Chrome".</summary>
    internal static string AppName(string aumid)
    {
        if (aumid.Contains("Spotify", StringComparison.OrdinalIgnoreCase)) return "Spotify";
        var name = aumid.Contains('!') ? aumid[(aumid.LastIndexOf('!') + 1)..] : aumid;
        name = Path.GetFileNameWithoutExtension(name);
        if (name.Contains('.')) name = name[(name.LastIndexOf('.') + 1)..];
        return name.Length == 0 ? "" : char.ToUpperInvariant(name[0]) + name[1..];
    }

    public Task PlayPauseAsync() => Do(s => s.TryTogglePlayPauseAsync().AsTask());
    public Task NextAsync() => Do(s => s.TrySkipNextAsync().AsTask());
    public Task PreviousAsync() => Do(s => s.TrySkipPreviousAsync().AsTask());

    public Task SetVolumeAsync(byte percent)
    {
        lock (_devices)
            if (_speaker is not null) _speaker.AudioEndpointVolume.MasterVolumeLevelScalar = Math.Clamp(percent, (byte)0, (byte)100) / 100f;
        return Task.CompletedTask;
    }

    Task Do(Func<GlobalSystemMediaTransportControlsSession, Task<bool>> action) =>
        _session is { } s ? action(s) : Task.CompletedTask;

    public void Dispose()
    {
        if (_watcher is not null)
            try { _devices.UnregisterEndpointNotificationCallback(_watcher); } catch (Exception) { }
        _speaker?.Dispose();
        _devices.Dispose();
    }
}
