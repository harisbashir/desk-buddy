using System.Globalization;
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
    /// <summary>City for the board's weather, e.g. "Springfield" or "London, CA"; empty = no weather.</summary>
    public string City { get; set; } = "";
    public bool Fahrenheit { get; set; } = !RegionInfo.CurrentRegion.IsMetric;
    /// <summary>The three quick actions on the board's Home page, from <see cref="PcActions"/>.</summary>
    public List<string> HomeActions { get; set; } = DefaultHomeActions();
    /// <summary>The user said No to installing the PawnIO sensor driver: don't ask again at start (Settings still offers it).</summary>
    public bool PawnIoDeclined { get; set; }

    /// <summary>Actions the board can show on Home, with their names in Settings.</summary>
    public static readonly IReadOnlyList<(string Id, string Label)> PcActions =
    [
        ("mic", "Mic mute"), ("mute", "Speaker mute"), ("output", "Switch output"),
        ("lock", "Lock PC"), ("sleep", "Sleep PC"), ("screenshot", "Screenshot"),
    ];

    static List<string> DefaultHomeActions() => ["mic", "output", "lock"];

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
        var home = c.HomeActions ?? [];
        if (home.Count != 3 || home.Distinct().Count() != 3 || home.Any(h => !PcActions.Any(a => a.Id == h)))
            c.HomeActions = DefaultHomeActions();
        c.City ??= "";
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
