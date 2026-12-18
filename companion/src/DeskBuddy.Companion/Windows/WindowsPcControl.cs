using System.Diagnostics;
using System.Runtime.InteropServices;
using DeskBuddy.Core;
using NAudio.CoreAudioApi;

namespace DeskBuddy.Companion.Windows;

/// <summary>
/// The board's PC actions on Windows: mic and speaker mute on the default devices, cycling the default
/// playback device, lock, sleep and Snipping Tool. State is polled once a second, which also catches
/// changes made in Windows itself.
/// </summary>
public sealed class WindowsPcControl : IPcControl, IDisposable
{
    static readonly TimeSpan MacEvery = TimeSpan.FromMinutes(1);

    readonly MMDeviceEnumerator _devices = new();
    readonly object _gate = new();
    readonly System.Threading.Timer _poll;
    string? _mac;
    DateTime _macAt = DateTime.MinValue;
    bool _disposed;

    public WindowsPcControl()
    {
        Current = Read();
        _poll = new System.Threading.Timer(_ => Poll(), null, 1000, 1000);
    }

    public event Action? Changed;
    public PcControlState Current { get; private set; }

    void Poll()
    {
        PcControlState next;
        lock (_gate)
        {
            if (_disposed) return;
            next = Read();
            if (next == Current) return;
            Current = next;
        }
        Changed?.Invoke();
    }

    PcControlState Read()
    {
        bool? mic = null;
        bool muted = false;
        string output = "";
        try
        {
            using var d = _devices.GetDefaultAudioEndpoint(DataFlow.Capture, Role.Console);
            mic = d.AudioEndpointVolume.Mute;
        }
        catch (Exception) { }  // no microphone
        try
        {
            using var d = _devices.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia);
            muted = d.AudioEndpointVolume.Mute;
            output = d.FriendlyName;
        }
        catch (Exception) { }  // no playback device
        if (DateTime.UtcNow - _macAt > MacEvery)
        {
            _mac = WakeMac.Find();
            _macAt = DateTime.UtcNow;
        }
        return new PcControlState(mic, muted, output, _mac);
    }

    /// <summary>Mutes or unmutes the default microphone, and the default communications one when it's a different device.</summary>
    public void MicToggle()
    {
        lock (_gate)
        {
            try
            {
                using var main = _devices.GetDefaultAudioEndpoint(DataFlow.Capture, Role.Console);
                bool mute = !main.AudioEndpointVolume.Mute;
                main.AudioEndpointVolume.Mute = mute;
                try
                {
                    using var comms = _devices.GetDefaultAudioEndpoint(DataFlow.Capture, Role.Communications);
                    if (comms.ID != main.ID) comms.AudioEndpointVolume.Mute = mute;
                }
                catch (Exception) { }
            }
            catch (Exception) { }
        }
        Poll();
    }

    public void MuteToggle()
    {
        lock (_gate)
        {
            try
            {
                using var d = _devices.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia);
                d.AudioEndpointVolume.Mute = !d.AudioEndpointVolume.Mute;
            }
            catch (Exception) { }
        }
        Poll();
    }

    public void OutputNext()
    {
        lock (_gate)
        {
            try
            {
                var all = _devices.EnumerateAudioEndPoints(DataFlow.Render, DeviceState.Active)
                    .OrderBy(d => d.FriendlyName, StringComparer.CurrentCultureIgnoreCase).ToList();
                try
                {
                    if (all.Count < 2) return;
                    string current;
                    using (var d = _devices.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia)) current = d.ID;
                    int i = all.FindIndex(d => d.ID == current);
                    var next = all[(i + 1) % all.Count].ID;
                    var policy = (IPolicyConfig)new PolicyConfigClient();
                    try
                    {
                        foreach (var role in new[] { Role.Console, Role.Multimedia, Role.Communications })
                            policy.SetDefaultEndpoint(next, role);
                    }
                    finally { Marshal.ReleaseComObject(policy); }
                }
                finally { foreach (var d in all) d.Dispose(); }
            }
            catch (Exception) { }
        }
        Poll();
    }

    public void Lock() => LockWorkStation();

    /// <summary>Sleeps a moment later, so the board's tap gets its answer before the link goes down.</summary>
    public void Sleep() => _ = Task.Delay(500).ContinueWith(_ => SetSuspendState(false, false, false), TaskScheduler.Default);

    public void Screenshot() => OpenAsUser("ms-screenclip:");

    /// <summary>Spotify (desktop or Store version), else Windows' Media Player.</summary>
    public void OpenMusicApp() => OpenAsUser(HasUriHandler("spotify") ? "spotify:" : "mswindowsmusic:");

    /// <summary>
    /// Asks Windows whether anything handles the scheme: a desktop app (registry) or a packaged
    /// Store app (declared in its manifest, so it has no classic HKCR key).
    /// </summary>
    static bool HasUriHandler(string scheme)
    {
        foreach (var what in new[] { AssocStrExecutable, AssocStrAppId })
        {
            uint len = 0;
            try
            {
                if (AssocQueryString(AssocFIsProtocol | AssocFNoTruncate, what, scheme, null, null, ref len) is 0 or 1 && len > 1)
                    return true;
            }
            catch (Exception) { }
        }
        return false;
    }

    const uint AssocFNoTruncate = 0x20, AssocFIsProtocol = 0x1000;
    const uint AssocStrExecutable = 2, AssocStrAppId = 21;

    [DllImport("shlwapi.dll", CharSet = CharSet.Unicode)]
    static extern int AssocQueryString(uint flags, uint str, string assoc, string? extra,
        [Out] System.Text.StringBuilder? output, ref uint length);

    static void OpenAsUser(string uri)
    {
        if (Elevation.ShellExecuteAsUser(uri, "") == true) return;
        try { Process.Start(new ProcessStartInfo(uri) { UseShellExecute = true })?.Dispose(); }
        catch (Exception) { }
    }

    public void Dispose()
    {
        lock (_gate)
        {
            _disposed = true;
            _poll.Dispose();
            _devices.Dispose();
        }
    }

    [DllImport("user32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool LockWorkStation();

    [DllImport("powrprof.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.U1)]
    static extern bool SetSuspendState([MarshalAs(UnmanagedType.U1)] bool hibernate, [MarshalAs(UnmanagedType.U1)] bool force,
        [MarshalAs(UnmanagedType.U1)] bool disableWakeEvent);

    // Windows' own (undocumented but long-stable, Windows 7 to 11) way to change the default audio device;
    // the Sound settings page uses it. Only SetDefaultEndpoint is called; the slots before it keep the vtable order.
    [ComImport, Guid("f8679f50-850a-41cf-9c72-430f290290c8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IPolicyConfig
    {
        [PreserveSig] int GetMixFormat(IntPtr a, IntPtr b);
        [PreserveSig] int GetDeviceFormat(IntPtr a, int b, IntPtr c);
        [PreserveSig] int ResetDeviceFormat(IntPtr a);
        [PreserveSig] int SetDeviceFormat(IntPtr a, IntPtr b, IntPtr c);
        [PreserveSig] int GetProcessingPeriod(IntPtr a, int b, IntPtr c, IntPtr d);
        [PreserveSig] int SetProcessingPeriod(IntPtr a, IntPtr b);
        [PreserveSig] int GetShareMode(IntPtr a, IntPtr b);
        [PreserveSig] int SetShareMode(IntPtr a, IntPtr b);
        [PreserveSig] int GetPropertyValue(IntPtr a, int b, IntPtr c, IntPtr d);
        [PreserveSig] int SetPropertyValue(IntPtr a, int b, IntPtr c, IntPtr d);
        [PreserveSig] int SetDefaultEndpoint([MarshalAs(UnmanagedType.LPWStr)] string deviceId, Role role);
        [PreserveSig] int SetEndpointVisibility(IntPtr a, int b);
    }

    [ComImport, Guid("870af99c-171d-4f9e-af0d-e63df40c2bc9")]
    class PolicyConfigClient { }
}
