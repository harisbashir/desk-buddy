using System.Net;

namespace DeskBuddy.Core.Tests;

public class MoonrakerProbeTests
{
    static (FakeBambuHandler H, HttpClient C) Make() { var h = new FakeBambuHandler(); return (h, new HttpClient(h)); }

    [Fact]
    public async Task Ready_ReturnsOk_AndSendsKey()
    {
        var (h, c) = Make();
        h.Routes["/printer/info"] = (_, _) => FakeBambuHandler.Json(new { result = new { state = "ready", hostname = "sv06" } });

        var r = await MoonrakerProbe.TestAsync(c, "http://printer.lan:7125/", "k1");

        Assert.True(r.Ok);
        Assert.Contains("ready", r.Message);
        Assert.Equal("http://printer.lan:7125/printer/info", h.Sent[0].Url);
        Assert.Equal("k1", h.Sent[0].Req.Headers.GetValues("X-Api-Key").Single());
    }

    [Fact]
    public async Task Unauthorized_SaysKey()
    {
        var (h, c) = Make();
        h.Routes["/printer/info"] = (_, _) => new HttpResponseMessage(HttpStatusCode.Unauthorized);
        var r = await MoonrakerProbe.TestAsync(c, "http://printer.lan:7125", null);
        Assert.False(r.Ok);
        Assert.Contains("API key", r.Message);
    }

    [Fact]
    public async Task Unreachable_SaysCouldNotReach()
    {
        var (h, c) = Make();
        h.Routes["/printer/info"] = (_, _) => throw new HttpRequestException("refused");
        var r = await MoonrakerProbe.TestAsync(c, "http://printer.lan:7125", null);
        Assert.False(r.Ok);
        Assert.Contains("reach", r.Message);
    }

    [Theory]
    [InlineData("")]
    [InlineData("not a url")]
    [InlineData("ftp://x")]
    public async Task BadUrl_Rejected(string url)
    {
        var (_, c) = Make();
        Assert.False((await MoonrakerProbe.TestAsync(c, url, null)).Ok);
    }
}
