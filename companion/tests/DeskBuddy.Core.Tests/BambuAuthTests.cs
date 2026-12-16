using System.Net;
using System.Text;
using System.Text.Json;
using DeskBuddy.Core.Bambu;
using Microsoft.Extensions.Time.Testing;

namespace DeskBuddy.Core.Tests;

/// <summary>Routes requests by path to canned responses and records what was sent.</summary>
sealed class FakeBambuHandler : HttpMessageHandler
{
    public readonly Dictionary<string, Func<HttpRequestMessage, string?, HttpResponseMessage>> Routes = new();
    public readonly List<(string Method, string Url, string? Body, HttpRequestMessage Req)> Sent = new();

    protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage req, CancellationToken ct)
    {
        var body = req.Content is null ? null : await req.Content.ReadAsStringAsync(ct);
        Sent.Add((req.Method.Method, req.RequestUri!.ToString(), body, req));
        return Routes.TryGetValue(req.RequestUri!.AbsolutePath, out var f)
            ? f(req, body)
            : new HttpResponseMessage(HttpStatusCode.NotFound);
    }

    public static HttpResponseMessage Json(object o, HttpStatusCode status = HttpStatusCode.OK) =>
        new(status) { Content = new StringContent(JsonSerializer.Serialize(o), Encoding.UTF8, "application/json") };
}

sealed class MemoryTokenStore : ITokenStore
{
    public BambuTokens? Tokens;
    public readonly List<BambuTokens> Saves = new();
    public BambuTokens? Load() => Tokens;
    public void Save(BambuTokens t) { Tokens = t; Saves.Add(t); }
    public void Clear() => Tokens = null;
}

public class BambuAuthTests
{
    const string Login = "/v1/user-service/user/login";
    const string Pref = "/v1/design-user-service/my/preference";
    static readonly DateTimeOffset Now = new(2026, 12, 16, 12, 0, 0, TimeSpan.Zero);

    readonly FakeBambuHandler _h = new();
    readonly MemoryTokenStore _store = new();
    readonly FakeTimeProvider _time = new(Now);

    BambuAuth Auth(string region = "global") => new(new HttpClient(_h), _store, region, _time);

    void UidRoute() => _h.Routes[Pref] = (_, _) => FakeBambuHandler.Json(new { uid = 1234567 });

    [Fact]
    public async Task Login_Direct_ReturnsDone()
    {
        _h.Routes[Login] = (_, _) => FakeBambuHandler.Json(new { accessToken = "acc", refreshToken = "ref", expiresIn = 7776000 });
        UidRoute();

        var step = await Auth().LoginAsync("a@b.c", "pw");

        var done = Assert.IsType<LoginStep.Done>(step);
        Assert.Equal(new BambuTokens("acc", "ref", Now.AddSeconds(7776000), "1234567"), done.Tokens);
        Assert.Equal(done.Tokens, _store.Tokens);
        Assert.StartsWith("https://api.bambulab.com/", _h.Sent[0].Url);
        Assert.Equal("Bearer acc", _h.Sent.Single(s => s.Url.EndsWith(Pref)).Req.Headers.Authorization!.ToString());
    }

    [Fact]
    public async Task Login_China_UsesCnHost()
    {
        _h.Routes[Login] = (_, _) => FakeBambuHandler.Json(new { accessToken = "acc", refreshToken = "ref", expiresIn = 100 });
        UidRoute();
        await Auth("china").LoginAsync("a@b.c", "pw");
        Assert.All(_h.Sent, s => Assert.StartsWith("https://api.bambulab.cn/", s.Url));
    }

    [Fact]
    public async Task Login_VerifyCode_RequestsCodeEmail()
    {
        _h.Routes[Login] = (_, _) => FakeBambuHandler.Json(new { loginType = "verifyCode" });
        _h.Routes["/v1/user-service/user/sendemail/code"] = (_, _) => new HttpResponseMessage(HttpStatusCode.OK);

        var step = await Auth().LoginAsync("a@b.c", "pw");

        Assert.IsType<LoginStep.NeedsEmailCode>(step);
        var send = _h.Sent.Single(s => s.Url.EndsWith("/sendemail/code"));
        using var doc = JsonDocument.Parse(send.Body!);
        Assert.Equal("a@b.c", doc.RootElement.GetProperty("email").GetString());
        Assert.Equal("codeLogin", doc.RootElement.GetProperty("type").GetString());
        Assert.Null(_store.Tokens);
    }

    [Fact]
    public async Task SubmitCode_Right_ReturnsDone()
    {
        _h.Routes[Login] = (_, body) => body!.Contains("\"code\":\"123456\"")
            ? FakeBambuHandler.Json(new { accessToken = "acc", refreshToken = "ref", expiresIn = 100 })
            : FakeBambuHandler.Json(new { code = 2 }, HttpStatusCode.BadRequest);
        UidRoute();
        Assert.IsType<LoginStep.Done>(await Auth().SubmitCodeAsync("a@b.c", "123456"));
    }

    [Fact]
    public async Task SubmitCode_Wrong_ReturnsFailedWithMessage()
    {
        _h.Routes[Login] = (_, _) => FakeBambuHandler.Json(new { code = 2 }, HttpStatusCode.BadRequest);

        var step = await Auth().SubmitCodeAsync("a@b.c", "000000");

        var failed = Assert.IsType<LoginStep.Failed>(step);
        Assert.Contains("code", failed.Message, StringComparison.OrdinalIgnoreCase);
        Assert.Null(_store.Tokens);
    }

    [Fact]
    public async Task Login_WrongPassword_ReturnsFailed()
    {
        _h.Routes[Login] = (_, _) => new HttpResponseMessage(HttpStatusCode.BadRequest) { Content = new StringContent("Incorrect password") };
        var failed = Assert.IsType<LoginStep.Failed>(await Auth().LoginAsync("a@b.c", "bad"));
        Assert.Contains("password", failed.Message, StringComparison.OrdinalIgnoreCase);
    }

    [Fact]
    public async Task Login_NetworkError_ReturnsFailed()
    {
        _h.Routes[Login] = (_, _) => throw new HttpRequestException("no route");
        Assert.IsType<LoginStep.Failed>(await Auth().LoginAsync("a@b.c", "pw"));
    }

    [Fact]
    public async Task Login_Tfa_ReturnsNeedsTotp()
    {
        _h.Routes[Login] = (_, _) => FakeBambuHandler.Json(new { loginType = "tfa", tfaKey = "k1" });
        var step = await Auth().LoginAsync("a@b.c", "pw");
        Assert.Equal("k1", Assert.IsType<LoginStep.NeedsTotp>(step).TfaKey);
    }

    [Fact]
    public async Task SubmitTotp_ReadsTokenCookie()
    {
        _h.Routes["/api/csrf"] = (_, _) =>
        {
            var r = new HttpResponseMessage(HttpStatusCode.NoContent);
            r.Headers.Add("Set-Cookie", "bbl_csrf_token=csrf1; Path=/; Secure");
            return r;
        };
        _h.Routes["/api/sign-in/tfa"] = (req, _) =>
        {
            if (!req.Headers.TryGetValues("x-bbl-csrf-token", out var v) || v.Single() != "csrf1")
                return new HttpResponseMessage(HttpStatusCode.Forbidden);
            var r = new HttpResponseMessage(HttpStatusCode.OK);
            r.Headers.Add("Set-Cookie", "token=tok1; Path=/; HttpOnly");
            return r;
        };
        UidRoute();

        var step = await Auth().SubmitTotpAsync("k1", "654321");

        var done = Assert.IsType<LoginStep.Done>(step);
        Assert.Equal("tok1", done.Tokens.Access);
        Assert.StartsWith("https://bambulab.com/api/sign-in/tfa", _h.Sent.Single(s => s.Url.Contains("tfa")).Url);
    }

    [Fact]
    public async Task Devices_ParsesBindList()
    {
        _store.Tokens = new BambuTokens("acc", "ref", Now.AddDays(60), "1");
        _h.Routes["/v1/iot-service/api/user/bind"] = (_, _) => FakeBambuHandler.Json(new
        {
            devices = new[] { new { dev_id = "SER1", name = "A1 mini", dev_product_name = "A1 mini", dev_model_name = "N1", online = true } },
        });

        var list = await Auth().DevicesAsync();

        Assert.Equal(new BambuDevice("SER1", "A1 mini", "A1 mini", true), Assert.Single(list));
    }

    [Fact]
    public async Task Refresh_WhenUnder14Days()
    {
        _store.Tokens = new BambuTokens("old", "ref", Now.AddDays(10), "1");
        _h.Routes["/v1/user-service/user/refreshtoken"] = (_, body) => body!.Contains("\"refreshToken\":\"ref\"")
            ? FakeBambuHandler.Json(new { accessToken = "new", refreshToken = "ref2", expiresIn = 7776000 })
            : new HttpResponseMessage(HttpStatusCode.BadRequest);

        var auth = Auth();
        Assert.True(await auth.RefreshIfNeededAsync(Now));

        Assert.Equal(new BambuTokens("new", "ref2", Now.AddSeconds(7776000), "1"), _store.Tokens);
        Assert.False(auth.NeedsSignIn);
    }

    [Fact]
    public async Task Refresh_NotNeeded_WhenOver14Days()
    {
        _store.Tokens = new BambuTokens("acc", "ref", Now.AddDays(30), "1");
        Assert.True(await Auth().RefreshIfNeededAsync(Now));
        Assert.Empty(_h.Sent);
    }

    [Fact]
    public async Task Refresh_Failure_ClearsTokens_AndFlagsSignIn()
    {
        _store.Tokens = new BambuTokens("old", "ref", Now.AddDays(3), "1");
        _h.Routes["/v1/user-service/user/refreshtoken"] = (_, _) => new HttpResponseMessage(HttpStatusCode.Unauthorized);
        var auth = Auth();
        var flagged = 0;
        auth.SignInNeeded += () => flagged++;

        Assert.False(await auth.RefreshIfNeededAsync(Now));

        Assert.Null(_store.Tokens);
        Assert.True(auth.NeedsSignIn);
        Assert.Equal(1, flagged);
    }

    [Fact]
    public async Task Refresh_NetworkError_KeepsTokens()
    {
        _store.Tokens = new BambuTokens("old", "ref", Now.AddDays(3), "1");
        _h.Routes["/v1/user-service/user/refreshtoken"] = (_, _) => throw new HttpRequestException("offline");
        Assert.True(await Auth().RefreshIfNeededAsync(Now));
        Assert.NotNull(_store.Tokens);
    }

    [Fact]
    public async Task PasswordNeverPersisted()
    {
        _h.Routes[Login] = (_, _) => FakeBambuHandler.Json(new { accessToken = "acc", refreshToken = "ref", expiresIn = 100 });
        UidRoute();

        await Auth().LoginAsync("a@b.c", "s3cret-pw");

        var saved = Assert.Single(_store.Saves);
        Assert.DoesNotContain("s3cret-pw", JsonSerializer.Serialize(saved));
        Assert.DoesNotContain("a@b.c", JsonSerializer.Serialize(saved));
    }
}
