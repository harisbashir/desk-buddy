using DeskBuddy.Protocol;

namespace DeskBuddy.Core;

/// <summary>The PC's now-playing session and its transport controls.</summary>
public interface IMediaSource
{
    /// <summary>Raised when anything shown changes. Art is 96×96 RGBA, or null when the session has none.</summary>
    event Action<MediaInfo, byte[]?> Changed;
    MediaInfo Current { get; }
    byte[]? CurrentArt { get; }
    Task PlayPauseAsync();
    Task NextAsync();
    Task PreviousAsync();
    Task SetVolumeAsync(byte percent);
}
