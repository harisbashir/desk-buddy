using System.Globalization;
using System.Text;
using System.Text.Json;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core.Bambu;

/// <summary>
/// The printer's state built up from device/&lt;serial&gt;/report messages. Full reports (pushall) carry
/// everything; deltas carry only what changed, so fields not mentioned keep their value.
/// Not thread-safe.
/// </summary>
public sealed class BambuModel
{
    const int MaxFileBytes = 63;  // the board's buffer

    BambuStatus _s = BambuStatus.NotSetUp;
    // Deltas only say which tray is loaded; the colours come from a full report.
    int _trayNow = 255;  // 0-3 AMS lite slot, 254 external spool, 255 none
    readonly uint[] _trayRgb = new uint[4];
    uint _externalRgb;

    public BambuStatus Status => _s;

    public void Reset()
    {
        _s = BambuStatus.NotSetUp;
        _trayNow = 255;
        Array.Clear(_trayRgb);
        _externalRgb = 0;
    }

    /// <summary>Printer unreachable: forget the last job so nothing stale is shown.</summary>
    public void SetOffline()
    {
        Reset();
        _s = _s with { Phase = BambuPhase.Offline };
    }

    public void SetTokenExpired(bool expired) => _s = _s with { TokenExpired = expired };

    /// <summary>Merges one report. Anything outside "print" and malformed input are ignored.</summary>
    public void Merge(string json)
    {
        JsonDocument doc;
        try { doc = JsonDocument.Parse(json); }
        catch (JsonException) { return; }
        using (doc)
        {
            if (doc.RootElement.ValueKind != JsonValueKind.Object ||
                !doc.RootElement.TryGetProperty("print", out var p) || p.ValueKind != JsonValueKind.Object) return;
            Apply(p);
        }
    }

    void Apply(JsonElement p)
    {
        var s = _s;
        var before = s.Phase;
        if (Str(p, "gcode_state") is { } state) s = s with { Phase = PhaseFrom(state) };
        if (Int(p, "mc_percent") is { } pct) s = s with { Pct = pct };
        if (Int(p, "mc_remaining_time") is { } rem) s = s with { RemainMin = rem };
        if (Int(p, "layer_num") is { } layer) s = s with { Layer = layer };
        if (Int(p, "total_layer_num") is { } layers) s = s with { Layers = layers };
        if (Num(p, "nozzle_temper") is { } n) s = s with { Nozzle = n };
        if (Num(p, "nozzle_target_temper") is { } nt) s = s with { NozzleTarget = nt };
        if (Num(p, "bed_temper") is { } b) s = s with { Bed = b };
        if (Num(p, "bed_target_temper") is { } bt) s = s with { BedTarget = bt };
        if (Str(p, "subtask_name") is { } name) s = s with { File = Truncate(name, MaxFileBytes) };

        if (p.TryGetProperty("hms", out var hms) && hms.ValueKind == JsonValueKind.Array)
        {
            if (hms.GetArrayLength() == 0) s = s with { Error = "" };
            else
            {
                uint attr = UInt(hms[0], "attr"), code = UInt(hms[0], "code");
                s = s with { Error = $"HMS {attr >> 16:X4}_{attr & 0xFFFF:X4}_{code >> 16:X4}_{code & 0xFFFF:X4}" };
            }
        }

        bool trayChanged = false;
        if (p.TryGetProperty("ams", out var ams) && ams.ValueKind == JsonValueKind.Object)
        {
            if (ams.TryGetProperty("ams", out var units) && units.ValueKind == JsonValueKind.Array)
            {
                foreach (var unit in units.EnumerateArray())
                {
                    if (unit.ValueKind != JsonValueKind.Object || Int(unit, "id") != 0) continue;  // A1 mini: one AMS lite
                    if (!unit.TryGetProperty("tray", out var trays) || trays.ValueKind != JsonValueKind.Array) continue;
                    foreach (var t in trays.EnumerateArray())
                    {
                        if (t.ValueKind != JsonValueKind.Object || Int(t, "id") is not int id || id is < 0 or > 3) continue;
                        _trayRgb[id] = ParseColor(Str(t, "tray_color"));
                        trayChanged = true;
                    }
                }
            }
            if (Int(ams, "tray_now") is { } now)
            {
                _trayNow = now is < 0 or > 255 ? 255 : now;
                trayChanged = true;
            }
        }
        if (p.TryGetProperty("vt_tray", out var vt) && vt.ValueKind == JsonValueKind.Object && Str(vt, "tray_color") is { } ext)
        {
            _externalRgb = ParseColor(ext);
            trayChanged = true;
        }
        if (trayChanged)
            s = s with { Color = _trayNow < 4 ? _trayRgb[_trayNow] : _trayNow == 254 ? _externalRgb : 0 };

        // Any report proves the printer is there, even a delta without gcode_state.
        if (s.Phase == before && before is BambuPhase.Offline or BambuPhase.NotSetUp) s = s with { Phase = BambuPhase.Idle };
        _s = s;
    }

    static BambuPhase PhaseFrom(string s) => s switch
    {
        "IDLE" => BambuPhase.Idle,
        "PREPARE" or "SLICING" => BambuPhase.Preparing,
        "RUNNING" => BambuPhase.Printing,
        "PAUSE" => BambuPhase.Paused,
        "FINISH" => BambuPhase.Finished,
        "FAILED" => BambuPhase.Failed,
        _ => BambuPhase.Idle,  // unknown future state: show the printer as present, not printing
    };

    /// <summary>"RRGGBBAA" → 0xFFRRGGBB; empty, malformed or fully transparent → 0.</summary>
    static uint ParseColor(string? s)
    {
        if (s is null || s.Length < 6) return 0;
        if (s.Length >= 8 && s.AsSpan(6, 2).SequenceEqual("00")) return 0;
        return uint.TryParse(s.AsSpan(0, 6), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out var rgb)
            ? 0xFF000000u | rgb : 0;
    }

    static string Truncate(string s, int maxBytes)
    {
        if (Encoding.UTF8.GetByteCount(s) <= maxBytes) return s;
        var sb = new StringBuilder();
        int bytes = 0;
        foreach (var r in s.EnumerateRunes())
        {
            if (bytes + r.Utf8SequenceLength > maxBytes) break;
            bytes += r.Utf8SequenceLength;
            sb.Append(r.ToString());
        }
        return sb.ToString();
    }

    static string? Str(JsonElement o, string name) =>
        o.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.String ? v.GetString() : null;

    // Bambu sends numbers as strings or numbers, depending on the field and firmware.
    static double? Double(JsonElement o, string name)
    {
        if (!o.TryGetProperty(name, out var v)) return null;
        if (v.ValueKind == JsonValueKind.Number && v.TryGetDouble(out var d)) return d;
        if (v.ValueKind == JsonValueKind.String &&
            double.TryParse(v.GetString(), NumberStyles.Float, CultureInfo.InvariantCulture, out d)) return d;
        return null;
    }

    static int? Int(JsonElement o, string name) =>
        Double(o, name) is { } d && d is >= int.MinValue and <= int.MaxValue ? (int)d : null;

    static float? Num(JsonElement o, string name) => Double(o, name) is { } d ? (float)d : null;

    static uint UInt(JsonElement o, string name) =>
        o.ValueKind == JsonValueKind.Object && Double(o, name) is { } d && d is >= 0 and <= uint.MaxValue ? (uint)d : 0;
}
