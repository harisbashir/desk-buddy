using System.Net;
using System.Net.Http.Headers;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace DeskBuddy.Core.Bambu;

public abstract record LoginStep
{
    public sealed record Done(BambuTokens Tokens) : LoginStep;
    /// <summary>Bambu emailed a code; pass it to <see cref="BambuAuth.SubmitCodeAsync"/>.</summary>
    public sealed record NeedsEmailCode : LoginStep;
    /// <summary>The account uses an authenticator app; pass its code to <see cref="BambuAuth.SubmitTotpAsync"/>.</summary>
    public sealed record NeedsTotp(string TfaKey) : LoginStep;
    public sealed record Failed(string Message) : LoginStep;
}

/// <summary>
/// Bambu Cloud sign-in for the board's printer status.
/// These endpoints are unofficial. They mirror the ha-bambulab integration (pybambu/bambu_cloud.py, checked
/// 2026-12-16) and Bambu can change them at any time. The password is sent once and never kept.
/// </summary>
public sealed class BambuAuth
{
    static readonly TimeSpan RefreshWindow = TimeSpan.FromDays(14);
    static readonly TimeSpan FallbackLifetime = TimeSpan.FromDays(90);

    readonly HttpClient _http;
    readonly ITokenStore _store;
    readonly TimeProvider _time;
    readonly string _api;   // https://api.bambulab.com
    readonly string _site;  // https://bambulab.com (2FA)

    public BambuAuth(HttpClient http, ITokenStore store, string region, TimeProvider? time = null)
    {
        _http = http;
        _store = store;
        _time = time ?? TimeProvider.System;
        var tld = string.Equals(region, "china", StringComparison.OrdinalIgnoreCase) ? "cn" : "com";
        _api = $"https://api.bambulab.{tld}";
        _site = $"https://bambulab.{tld}";
    }

    /// <summary>True once stored tokens were rejected or are missing: the person must sign in again.</summary>
    public bool NeedsSignIn { get; private set; }
    public event Action? SignInNeeded;

    public BambuTokens? Tokens => _store.Load();

    public Task<LoginStep> LoginAsync(string email, string password) =>
        Guard(async () =>
        {
            using var res = await PostAsync($"{_api}/v1/user-service/user/login",
                new { account = email, password, apiError = "" }).ConfigureAwait(false);
            var text = await res.Content.ReadAsStringAsync().ConfigureAwait(false);
            if (!res.IsSuccessStatusCode)
                return Fail(res.StatusCode, text, text.Contains("Incorrect password", StringComparison.OrdinalIgnoreCase)
                    ? "Incorrect email or password." : null);
            var json = Parse(text);
            switch ((string?)json?["loginType"])
            {
                case "verifyCode":
                    using (var send = await PostAsync($"{_api}/v1/user-service/user/sendemail/code",
                               new { email, type = "codeLogin" }).ConfigureAwait(false))
                    {
                        if (!send.IsSuccessStatusCode)
                            return new LoginStep.Failed("Bambu couldn't send the sign-in code. Try again in a minute.");
                    }
                    return new LoginStep.NeedsEmailCode();
                case "tfa":
                    var key = (string?)json?["tfaKey"];
                    return string.IsNullOrEmpty(key)
                        ? new LoginStep.Failed("Bambu asked for two-factor sign-in but sent no key. Try again.")
                        : new LoginStep.NeedsTotp(key);
            }
            return await CompleteAsync(json).ConfigureAwait(false);
        });

    public Task<LoginStep> SubmitCodeAsync(string email, string code) =>
        Guard(async () =>
        {
            using var res = await PostAsync($"{_api}/v1/user-service/user/login",
                new { account = email, code = code.Trim() }).ConfigureAwait(false);
            var text = await res.Content.ReadAsStringAsync().ConfigureAwait(false);
            if (!res.IsSuccessStatusCode)
            {
                var c = (int?)Parse(text)?["code"];
                return Fail(res.StatusCode, text, c switch
                {
                    1 => "That code has expired. Bambu sent a new one; check your email.",
                    2 => "That code isn't right. Check the email from Bambu and try again.",
                    _ => null,
                });
            }
            return await CompleteAsync(Parse(text)).ConfigureAwait(false);
        });

    public Task<LoginStep> SubmitTotpAsync(string tfaKey, string code) =>
        Guard(async () =>
        {
            using var csrfRes = await _http.SendAsync(Request(HttpMethod.Get, $"{_site}/api/csrf")).ConfigureAwait(false);
            var csrf = Cookie(csrfRes, "bbl_csrf_token");
            if (csrf is null) return new LoginStep.Failed("Bambu's sign-in page didn't respond as expected. Try again later.");

            var req = Request(HttpMethod.Post, $"{_site}/api/sign-in/tfa", new { tfaKey, tfaCode = code.Trim() });
            req.Headers.Add("x-bbl-csrf-token", csrf);
            req.Headers.Add("Cookie", $"bbl_csrf_token={csrf}");
            using var res = await _http.SendAsync(req).ConfigureAwait(false);
            var text = await res.Content.ReadAsStringAsync().ConfigureAwait(false);
            if (!res.IsSuccessStatusCode)
                return Fail(res.StatusCode, text, text.Contains("Incorrect code", StringComparison.OrdinalIgnoreCase)
                    ? "That authenticator code isn't right. Wait for the next one and try again." : null);
            var token = Cookie(res, "token");
            if (string.IsNullOrEmpty(token)) return new LoginStep.Failed("Bambu accepted the code but sent no session. Try again.");
            return await CompleteAsync(new JsonObject { ["accessToken"] = token }).ConfigureAwait(false);
        });

    public async Task<IReadOnlyList<BambuDevice>> DevicesAsync()
    {
        var tokens = _store.Load();
        if (tokens is null) return [];
        using var res = await _http.SendAsync(Request(HttpMethod.Get, $"{_api}/v1/iot-service/api/user/bind", token: tokens.Access))
            .ConfigureAwait(false);
        if (res.StatusCode == HttpStatusCode.Unauthorized) { FlagSignIn(); return []; }
        if (!res.IsSuccessStatusCode) return [];
        var json = Parse(await res.Content.ReadAsStringAsync().ConfigureAwait(false));
        if (json?["devices"] is not JsonArray arr) return [];
        return arr.OfType<JsonObject>()
            .Where(d => !string.IsNullOrEmpty((string?)d["dev_id"]))
            .Select(d => new BambuDevice(
                (string)d["dev_id"]!,
                (string?)d["name"] ?? "",
                (string?)d["dev_product_name"] ?? (string?)d["dev_model_name"] ?? "",
                (bool?)d["online"] ?? false))
            .ToList();
    }

    /// <summary>
    /// Refreshes the session when it has under 14 days left. Returns whether usable tokens remain.
    /// A rejected refresh clears the tokens and flags sign-in; a network failure keeps them for the next try.
    /// </summary>
    public async Task<bool> RefreshIfNeededAsync(DateTimeOffset now)
    {
        var tokens = _store.Load();
        if (tokens is null) { FlagSignIn(); return false; }
        if (tokens.Expires - now > RefreshWindow) return true;
        if (string.IsNullOrEmpty(tokens.Refresh))
        {
            if (tokens.Expires > now) return true;
            ExpireSession();
            return false;
        }
        try
        {
            using var res = await PostAsync($"{_api}/v1/user-service/user/refreshtoken",
                new { refreshToken = tokens.Refresh }).ConfigureAwait(false);
            var text = await res.Content.ReadAsStringAsync().ConfigureAwait(false);
            if (res.IsSuccessStatusCode && Parse(text) is { } json && !string.IsNullOrEmpty((string?)json["accessToken"]))
            {
                var access = (string)json["accessToken"]!;
                _store.Save(new BambuTokens(access, (string?)json["refreshToken"] ?? tokens.Refresh,
                    Expiry(json, access, now), tokens.Uid));
                NeedsSignIn = false;
                return true;
            }
            if ((int)res.StatusCode is >= 400 and < 500 && !IsBlocked(res.StatusCode, text))
            {
                ExpireSession();
                return false;
            }
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException) { }
        return tokens.Expires > now;  // try again later
    }

    public void SignOut()
    {
        _store.Clear();
        NeedsSignIn = true;
    }

    // ---- helpers ----

    async Task<LoginStep> CompleteAsync(JsonNode? json)
    {
        var access = (string?)json?["accessToken"];
        if (string.IsNullOrEmpty(access)) return new LoginStep.Failed("Bambu didn't return a session. Try again.");
        var uid = await UidAsync(access).ConfigureAwait(false);
        if (uid is null) return new LoginStep.Failed("Signed in, but Bambu didn't return your account ID. Try again.");
        var now = _time.GetUtcNow();
        var tokens = new BambuTokens(access, (string?)json?["refreshToken"] ?? "", Expiry(json, access, now), uid);
        _store.Save(tokens);
        NeedsSignIn = false;
        return new LoginStep.Done(tokens);
    }

    /// <summary>The numeric account id: the JWT's "username" (u_123) when present, else the preference endpoint.</summary>
    async Task<string?> UidAsync(string access)
    {
        var claim = (string?)JwtPayload(access)?["username"];
        if (claim is not null && claim.StartsWith("u_")) return claim[2..];
        using var res = await _http.SendAsync(Request(HttpMethod.Get, $"{_api}/v1/design-user-service/my/preference", token: access))
            .ConfigureAwait(false);
        if (!res.IsSuccessStatusCode) return null;
        var uid = Parse(await res.Content.ReadAsStringAsync().ConfigureAwait(false))?["uid"];
        return uid?.ToString() is { Length: > 0 } s ? s : null;
    }

    static DateTimeOffset Expiry(JsonNode? json, string access, DateTimeOffset now)
    {
        if (json?["expiresIn"] is JsonValue v && v.TryGetValue<long>(out var secs) && secs > 0) return now.AddSeconds(secs);
        if (JwtPayload(access)?["exp"] is JsonValue e && e.TryGetValue<long>(out var exp)) return DateTimeOffset.FromUnixTimeSeconds(exp);
        return now + FallbackLifetime;
    }

    static JsonNode? JwtPayload(string token)
    {
        var parts = token.Split('.');
        if (parts.Length != 3) return null;
        try
        {
            var b64 = parts[1].Replace('-', '+').Replace('_', '/');
            b64 = b64.PadRight(b64.Length + (4 - b64.Length % 4) % 4, '=');
            return JsonNode.Parse(Convert.FromBase64String(b64));
        }
        catch (Exception) { return null; }
    }

    void ExpireSession()
    {
        _store.Clear();
        FlagSignIn();
    }

    void FlagSignIn()
    {
        if (NeedsSignIn) return;
        NeedsSignIn = true;
        SignInNeeded?.Invoke();
    }

    static async Task<LoginStep> Guard(Func<Task<LoginStep>> f)
    {
        try { return await f().ConfigureAwait(false); }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException)
        {
            return new LoginStep.Failed("Couldn't reach Bambu. Check your internet connection and try again.");
        }
    }

    static LoginStep Fail(HttpStatusCode status, string text, string? known) =>
        new LoginStep.Failed(known ?? (IsBlocked(status, text)
            ? "Bambu is limiting sign-ins right now. Wait a few minutes and try again."
            : $"Bambu refused the sign-in ({(int)status}). Try again."));

    static bool IsBlocked(HttpStatusCode s, string text) =>
        s == HttpStatusCode.TooManyRequests ||
        (s == HttpStatusCode.Forbidden && text.Contains("cloudflare", StringComparison.OrdinalIgnoreCase));

    Task<HttpResponseMessage> PostAsync(string url, object body) => _http.SendAsync(Request(HttpMethod.Post, url, body));

    static HttpRequestMessage Request(HttpMethod method, string url, object? body = null, string? token = null)
    {
        var req = new HttpRequestMessage(method, url);
        req.Headers.UserAgent.ParseAdd("DeskBuddy/0.1");
        req.Headers.Accept.Add(new MediaTypeWithQualityHeaderValue("application/json"));
        req.Headers.Add("X-BBL-Client-Name", "DeskBuddy");
        req.Headers.Add("X-BBL-Client-Type", "homeautomation");
        req.Headers.Add("X-BBL-Client-Version", "01.00.00.00");
        req.Headers.Add("X-BBL-Language", "en-US");
        if (token is not null) req.Headers.Authorization = new AuthenticationHeaderValue("Bearer", token);
        if (body is not null) req.Content = new StringContent(JsonSerializer.Serialize(body), Encoding.UTF8, "application/json");
        return req;
    }

    static JsonNode? Parse(string text)
    {
        try { return JsonNode.Parse(text); }
        catch (Exception) { return null; }
    }

    static string? Cookie(HttpResponseMessage res, string name)
    {
        if (!res.Headers.TryGetValues("Set-Cookie", out var values)) return null;
        foreach (var v in values)
        {
            var first = v.Split(';', 2)[0];
            var eq = first.IndexOf('=');
            if (eq > 0 && first[..eq].Trim() == name) return first[(eq + 1)..].Trim();
        }
        return null;
    }
}
