namespace DeskBuddy.Core;

/// <summary>What the board shows for the PC's controls. MicMuted is null when there is no microphone; Mac is
/// the wired-up network card's address (AA:BB:CC:DD:EE:FF) for Wake-on-LAN, or null.</summary>
public sealed record PcControlState(bool? MicMuted, bool Muted, string Output, string? Mac);

/// <summary>PC actions the board can trigger from its Home, Apps and Music pages.</summary>
public interface IPcControl
{
    /// <summary>Raised when anything in <see cref="Current"/> changes.</summary>
    event Action? Changed;
    PcControlState Current { get; }
    void MicToggle();
    void MuteToggle();
    /// <summary>Makes the next active playback device the default.</summary>
    void OutputNext();
    void Lock();
    void Sleep();
    void Screenshot();
    /// <summary>Opens Spotify, or the PC's default music app when Spotify isn't installed.</summary>
    void OpenMusicApp();
}
