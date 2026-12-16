using System.Text.Json;
using System.Text.Json.Serialization;

namespace DeskBuddy.Core;

/// <summary>A launcher button: a name, an exe path or URI, and optional arguments.</summary>
/// <param name="IconPath">Optional image (.png, .ico, .exe) to use instead of the icon found for Target.</param>
public sealed record AppEntry(string Name, string Target, string? Args, string? IconPath = null);

/// <summary>
/// Companion settings, stored as JSON. Holds no secrets: the Bambu tokens, the Moonraker key and the
/// pairing key live in their own DPAPI-protected files.
/// </summary>
public sealed class Config
{
    public const int MaxApps = 6;

    public static string DefaultPath => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "DeskBuddy", "config.json");

    public List<AppEntry> Apps { get; set; } = DefaultApps();
    /// <summary>Host or host:port used when desk-buddy.local does not resolve.</summary>
    public string? ManualAddress { get; set; }
    public string? MoonrakerUrl { get; set; }
    /// <summary>Kept out of config.json; the app persists it in its secret store.</summary>
    [JsonIgnore] public string? MoonrakerKey { get; set; }
    /// <summary>"global" or "china".</summary>
    public string BambuRegion { get; set; } = "global";
    /// <summary>The A1 mini shown on the board; picked after Bambu sign-in.</summary>
    public string? BambuSerial { get; set; }
    /// <summary>Board backlight, 0–255.</summary>
    public byte Brightness { get; set; } = 200;
    /// <summary>Seconds without touch before the board dims; 0 = never.</summary>
    public ushort IdleDimS { get; set; } = 300;

    static List<AppEntry> DefaultApps() =>
    [
        new("Spotify", "spotify:", null),
        new("WhatsApp", "whatsapp:", null),
        new("Gmail", "https://mail.google.com/", null),
    ];

    static readonly JsonSerializerOptions Json = new() { WriteIndented = true };

    /// <summary>Reads settings; a missing or unreadable file gives the defaults.</summary>
    public static Config Load(string path)
    {
        Config? c = null;
        try
        {
            if (File.Exists(path)) c = JsonSerializer.Deserialize<Config>(File.ReadAllText(path), Json);
        }
        catch (Exception e) when (e is JsonException or IOException or UnauthorizedAccessException) { }
        c ??= new Config();
        c.Apps = (c.Apps ?? []).Where(a => a is not null && !string.IsNullOrWhiteSpace(a.Target)).Take(MaxApps).ToList();
        return c;
    }

    /// <summary>Writes settings atomically (temp file, then replace).</summary>
    public void Save(string path)
    {
        if (Apps.Count > MaxApps) Apps = Apps.Take(MaxApps).ToList();
        Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(path))!);
        var tmp = path + ".tmp";
        File.WriteAllText(tmp, JsonSerializer.Serialize(this, Json));
        File.Move(tmp, path, overwrite: true);
    }
}
