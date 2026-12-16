namespace DeskBuddy.Core;

public enum LaunchResult { Ok, NotFound, Failed }

/// <summary>Opens launcher entries and supplies their icons.</summary>
public interface ILauncher
{
    LaunchResult Launch(AppEntry app);
    /// <summary>48×48 RGBA icon, or null when none can be found (the board then shows the name only).</summary>
    byte[]? IconRgba48(AppEntry app);
}
