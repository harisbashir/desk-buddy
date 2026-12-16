using System.Net;
using System.Net.Http.Headers;
using System.Security.Cryptography;
using System.Text.Json;

namespace DeskBuddy.Core;

public sealed record ReleaseInfo(Version Version, string Tag, string Notes, Uri? AppUrl, Uri? FirmwareUrl,
    string? AppSha256, string? FirmwareSha256);

/// <summary>Looks for a newer Desk Buddy release on GitHub (assets DeskBuddy.exe and firmware.bin) and downloads them.</summary>
public sealed class Updater(HttpClient http, string repo = "harisbashir/desk-buddy")
{
    public const string AppAsset = "DeskBuddy.exe";
    public const string FirmwareAsset = "firmware.bin";

    /// <summary>The latest release when it is newer than <paramref name="current"/>; null when not, or when there are no releases yet.
    /// Network and rate-limit failures throw <see cref="HttpRequestException"/>.</summary>
    public async Task<ReleaseInfo?> CheckAsync(Version current, CancellationToken ct = default) =>
        await LatestAsync(ct).ConfigureAwait(false) is { } r && r.Version > Normalize(current) ? r : null;

    /// <summary>The latest published release, or null when there are none (or its tag has no version).</summary>
    public async Task<ReleaseInfo?> LatestAsync(CancellationToken ct = default)
    {
        using var req = new HttpRequestMessage(HttpMethod.Get, $"https://api.github.com/repos/{repo}/releases/latest");
        req.Headers.UserAgent.Add(new ProductInfoHeaderValue("DeskBuddy", "1"));
        req.Headers.Accept.Add(new MediaTypeWithQualityHeaderValue("application/vnd.github+json"));
        using var res = await http.SendAsync(req, ct).ConfigureAwait(false);
        if (res.StatusCode == HttpStatusCode.NotFound) return null;
        res.EnsureSuccessStatusCode();
        using var doc = JsonDocument.Parse(await res.Content.ReadAsStreamAsync(ct).ConfigureAwait(false));
        var root = doc.RootElement;
        var tag = root.TryGetProperty("tag_name", out var t) ? t.GetString() ?? "" : "";
        if (ParseVersion(tag) is not { } version) return null;

        Uri? appUrl = null, fwUrl = null;
        string? appSha = null, fwSha = null;
        if (root.TryGetProperty("assets", out var assets) && assets.ValueKind == JsonValueKind.Array)
            foreach (var a in assets.EnumerateArray())
            {
                var name = a.TryGetProperty("name", out var n) ? n.GetString() : null;
                var url = a.TryGetProperty("browser_download_url", out var u) && Uri.TryCreate(u.GetString(), UriKind.Absolute, out var uri) ? uri : null;
                var digest = a.TryGetProperty("digest", out var d) && d.GetString() is { } s && s.StartsWith("sha256:", StringComparison.OrdinalIgnoreCase)
                    ? s[7..].ToLowerInvariant() : null;
                if (string.Equals(name, AppAsset, StringComparison.OrdinalIgnoreCase)) { appUrl = url; appSha = digest; }
                else if (string.Equals(name, FirmwareAsset, StringComparison.OrdinalIgnoreCase)) { fwUrl = url; fwSha = digest; }
            }
        var notes = root.TryGetProperty("body", out var b) ? b.GetString() ?? "" : "";
        return new ReleaseInfo(version, tag, notes, appUrl, fwUrl, appSha, fwSha);
    }

    /// <summary>Downloads an asset; when <paramref name="sha256"/> is given the bytes must match it.</summary>
    public async Task<byte[]> DownloadAsync(Uri url, string? sha256, IProgress<int>? percent = null, CancellationToken ct = default)
    {
        using var req = new HttpRequestMessage(HttpMethod.Get, url);
        req.Headers.UserAgent.Add(new ProductInfoHeaderValue("DeskBuddy", "1"));
        using var res = await http.SendAsync(req, HttpCompletionOption.ResponseHeadersRead, ct).ConfigureAwait(false);
        res.EnsureSuccessStatusCode();
        var total = res.Content.Headers.ContentLength;
        await using var src = await res.Content.ReadAsStreamAsync(ct).ConfigureAwait(false);
        using var dst = new MemoryStream();
        var buf = new byte[81920];
        int n;
        while ((n = await src.ReadAsync(buf, ct).ConfigureAwait(false)) > 0)
        {
            dst.Write(buf, 0, n);
            if (total > 0) percent?.Report((int)(dst.Length * 100 / total.Value));
        }
        var bytes = dst.ToArray();
        if (sha256 is not null && !string.Equals(Convert.ToHexString(SHA256.HashData(bytes)), sha256, StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("The download didn't match the release's checksum.");
        return bytes;
    }

    /// <summary>"v0.2.0" → 0.2.0, "0.1.0-ota" → 0.1.0, "1.4" → 1.4.0; null when there is no version in it.</summary>
    public static Version? ParseVersion(string? text)
    {
        if (string.IsNullOrWhiteSpace(text)) return null;
        var s = text.Trim().TrimStart('v', 'V');
        int cut = s.IndexOfAny(['-', '+', ' ']);
        if (cut >= 0) s = s[..cut];
        return Version.TryParse(s, out var v) ? Normalize(v) : null;
    }

    static Version Normalize(Version v) => new(v.Major, v.Minor, Math.Max(0, v.Build));
}
