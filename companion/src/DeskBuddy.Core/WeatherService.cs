using System.Globalization;
using System.Text.Json;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core;

/// <summary>Current weather for the board.</summary>
public interface IWeatherSource
{
    /// <summary>Raised when <see cref="Current"/> changes.</summary>
    event Action? Changed;
    /// <summary>Null when no city is set or it couldn't be found.</summary>
    Weather? Current { get; }
    /// <summary>When <see cref="Current"/> was last fetched successfully; null before the first fetch.</summary>
    DateTimeOffset? FetchedAt { get; }
}

/// <summary>
/// Weather from Open-Meteo (no account, no key) for the city in Settings, refreshed every 15 minutes. Only the
/// city name and its coordinates leave the PC.
/// </summary>
public sealed class WeatherService : IWeatherSource
{
    static readonly TimeSpan Every = TimeSpan.FromMinutes(15);
    static readonly TimeSpan Retry = TimeSpan.FromMinutes(2);
    static readonly TimeSpan RequestTimeout = TimeSpan.FromSeconds(15);

    readonly HttpClient _http;
    readonly Config _config;
    readonly TimeProvider _time;
    readonly SemaphoreSlim _busy = new(1, 1);
    readonly SemaphoreSlim _kick = new(0, 1);
    (string City, double Lat, double Lon, string Place)? _geo;

    public WeatherService(HttpClient http, Config config, TimeProvider time)
    {
        _http = http;
        _config = config;
        _time = time;
    }

    public event Action? Changed;
    public Weather? Current { get; private set; }
    public DateTimeOffset? FetchedAt { get; private set; }

    /// <summary>Call after the city or units change: looks the city up again and refreshes now.</summary>
    public void Reconfigure()
    {
        _geo = null;
        try { _kick.Release(); } catch (SemaphoreFullException) { }
    }

    public async Task RunAsync(CancellationToken ct)
    {
        while (!ct.IsCancellationRequested)
        {
            bool ok = await RefreshAsync(ct).ConfigureAwait(false);
            using var wake = CancellationTokenSource.CreateLinkedTokenSource(ct);
            var delay = Task.Delay(ok || string.IsNullOrWhiteSpace(_config.City) ? Every : Retry, _time, wake.Token);
            var kick = _kick.WaitAsync(wake.Token);
            try { await Task.WhenAny(delay, kick).ConfigureAwait(false); }
            finally { wake.Cancel(); }
            try { await Task.WhenAll(delay, kick).ConfigureAwait(false); } catch (OperationCanceledException) { }
        }
    }

    /// <summary>Fetches the weather once. False when there is no city, it wasn't found, or the request failed
    /// (the last good weather is kept then).</summary>
    public async Task<bool> RefreshAsync(CancellationToken ct)
    {
        await _busy.WaitAsync(ct).ConfigureAwait(false);
        try
        {
            var city = (_config.City ?? "").Trim();
            if (city.Length == 0)
            {
                Publish(null);
                return false;
            }
            using var timeout = CancellationTokenSource.CreateLinkedTokenSource(ct);
            timeout.CancelAfter(RequestTimeout);
            if (_geo is not { } g || g.City != city)
            {
                var found = await GeocodeAsync(city, timeout.Token).ConfigureAwait(false);
                if (found is null)
                {
                    Publish(null);
                    return false;
                }
                _geo = g = (city, found.Value.Lat, found.Value.Lon, found.Value.Place);
            }
            var wx = await ForecastAsync(g.Lat, g.Lon, g.Place, timeout.Token).ConfigureAwait(false);
            FetchedAt = _time.GetUtcNow();
            Publish(wx);
            return true;
        }
        catch (Exception e) when (e is HttpRequestException or JsonException or OperationCanceledException or KeyNotFoundException
                                       or InvalidOperationException or FormatException)
        {
            if (ct.IsCancellationRequested) throw;
            return false;  // offline or a bad reply: keep the last weather and retry soon
        }
        finally { _busy.Release(); }
    }

    void Publish(Weather? w)
    {
        if (w == Current) return;
        Current = w;
        Changed?.Invoke();
    }

    /// <summary>"Springfield" or "Springfield, Illinois" / "London, CA": the part after a comma picks among
    /// same-named places by country code, country or region.</summary>
    async Task<(double Lat, double Lon, string Place)?> GeocodeAsync(string city, CancellationToken ct)
    {
        var comma = city.IndexOf(',');
        var name = (comma < 0 ? city : city[..comma]).Trim();
        var within = comma < 0 ? "" : city[(comma + 1)..].Trim();
        var url = $"https://geocoding-api.open-meteo.com/v1/search?name={Uri.EscapeDataString(name)}&count=10&language=en&format=json";
        using var doc = JsonDocument.Parse(await _http.GetStringAsync(url, ct).ConfigureAwait(false));
        if (!doc.RootElement.TryGetProperty("results", out var results) || results.ValueKind != JsonValueKind.Array) return null;
        JsonElement? pick = null;
        foreach (var r in results.EnumerateArray())
        {
            if (within.Length == 0 || Matches(r, within))
            {
                pick = r;
                break;
            }
        }
        if (pick is not { } p) return null;
        return (p.GetProperty("latitude").GetDouble(), p.GetProperty("longitude").GetDouble(),
            p.TryGetProperty("name", out var n) ? n.GetString() ?? name : name);
    }

    static bool Matches(JsonElement r, string within)
    {
        bool Is(string field, bool exact) =>
            r.TryGetProperty(field, out var v) && v.ValueKind == JsonValueKind.String && v.GetString() is { } s &&
            (exact ? s.Equals(within, StringComparison.OrdinalIgnoreCase) : s.StartsWith(within, StringComparison.OrdinalIgnoreCase));
        return Is("country_code", true) || Is("country", false) || Is("admin1", false);
    }

    async Task<Weather> ForecastAsync(double lat, double lon, string place, CancellationToken ct)
    {
        var inv = CultureInfo.InvariantCulture;
        var url = "https://api.open-meteo.com/v1/forecast" +
                  $"?latitude={lat.ToString(inv)}&longitude={lon.ToString(inv)}" +
                  "&current=temperature_2m,weather_code,is_day&daily=temperature_2m_max,temperature_2m_min" +
                  "&timezone=auto&forecast_days=1" + (_config.Fahrenheit ? "&temperature_unit=fahrenheit" : "");
        using var doc = JsonDocument.Parse(await _http.GetStringAsync(url, ct).ConfigureAwait(false));
        var cur = doc.RootElement.GetProperty("current");
        var daily = doc.RootElement.GetProperty("daily");
        return new Weather(
            (float)cur.GetProperty("temperature_2m").GetDouble(),
            (float)daily.GetProperty("temperature_2m_max")[0].GetDouble(),
            (float)daily.GetProperty("temperature_2m_min")[0].GetDouble(),
            Kind(cur.GetProperty("weather_code").GetInt32()),
            !cur.TryGetProperty("is_day", out var d) || d.GetInt32() != 0,
            place);
    }

    /// <summary>WMO weather code → the board's weather kind.</summary>
    public static string Kind(int wmo) => wmo switch
    {
        0 => "clear",
        1 or 2 => "partly",
        45 or 48 => "fog",
        >= 51 and <= 57 => "drizzle",
        (>= 61 and <= 67) or (>= 80 and <= 82) => "rain",
        (>= 71 and <= 77) or 85 or 86 => "snow",
        >= 95 and <= 99 => "storm",
        _ => "cloudy",
    };
}
