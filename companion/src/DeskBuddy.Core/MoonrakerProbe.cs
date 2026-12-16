using System.Text.Json.Nodes;

namespace DeskBuddy.Core;

public sealed record ProbeResult(bool Ok, string Message);

/// <summary>Checks a Moonraker URL and key from the settings window before they go to the board.</summary>
public static class MoonrakerProbe
{
    public static async Task<ProbeResult> TestAsync(HttpClient http, string url, string? key)
    {
        if (!Uri.TryCreate(url.Trim(), UriKind.Absolute, out var baseUri) || baseUri.Scheme is not ("http" or "https"))
            return new(false, "Enter the printer's address, like http://192.168.1.50:7125");
        var req = new HttpRequestMessage(HttpMethod.Get, new Uri(baseUri, "/printer/info"));
        if (!string.IsNullOrWhiteSpace(key)) req.Headers.Add("X-Api-Key", key.Trim());
        try
        {
            using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(5));
            using var res = await http.SendAsync(req, cts.Token).ConfigureAwait(false);
            if ((int)res.StatusCode is 401 or 403) return new(false, "Moonraker refused the API key.");
            if (!res.IsSuccessStatusCode) return new(false, $"Moonraker answered with an error ({(int)res.StatusCode}).");
            var json = JsonNode.Parse(await res.Content.ReadAsStringAsync().ConfigureAwait(false));
            var state = (string?)json?["result"]?["state"] ?? "unknown";
            var host = (string?)json?["result"]?["hostname"];
            return new(true, host is null ? $"Connected. Klipper is {state}." : $"Connected to {host}. Klipper is {state}.");
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException)
        {
            return new(false, "Couldn't reach Moonraker at that address.");
        }
        catch (System.Text.Json.JsonException)
        {
            return new(false, "That address answered, but it isn't Moonraker.");
        }
    }
}
