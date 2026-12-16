namespace DeskBuddy.Core;

/// <summary>Companion settings. Holds no secrets: tokens and the pairing key live in their own stores.</summary>
public sealed class Config
{
    /// <summary>Host or host:port used when desk-buddy.local does not resolve.</summary>
    public string? ManualAddress { get; set; }
}
