using System.Net;
using System.Security.Cryptography;
using System.Text;
using DeskBuddy.Core;

namespace DeskBuddy.Core.Tests;

public class UpdaterTests
{
    sealed class Handler(Func<HttpRequestMessage, HttpResponseMessage> respond) : HttpMessageHandler
    {
        public List<HttpRequestMessage> Requests { get; } = new();
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage r, CancellationToken ct)
        {
            Requests.Add(r);
            return Task.FromResult(respond(r));
        }
    }

    static HttpResponseMessage Json(string body) =>
        new(HttpStatusCode.OK) { Content = new StringContent(body, Encoding.UTF8, "application/json") };

    const string Release = """
    {"tag_name":"v0.2.0","body":"Faster stats.","assets":[
      {"name":"DeskBuddy.exe","browser_download_url":"https://example.test/DeskBuddy.exe","digest":"sha256:aa"},
      {"name":"firmware.bin","browser_download_url":"https://example.test/firmware.bin","digest":"sha256:BB"},
      {"name":"notes.txt","browser_download_url":"https://example.test/notes.txt"}]}
    """;

    [Fact]
    public async Task Updater_NewerTag_ReturnsRelease()
    {
        var h = new Handler(_ => Json(Release));
        var info = await new Updater(new HttpClient(h)).CheckAsync(new Version(0, 1, 0));
        Assert.NotNull(info);
        Assert.Equal(new Version(0, 2, 0), info!.Version);
        Assert.Equal("v0.2.0", info.Tag);
        Assert.Equal("Faster stats.", info.Notes);
        Assert.Equal("https://example.test/DeskBuddy.exe", info.AppUrl!.ToString());
        Assert.Equal("https://example.test/firmware.bin", info.FirmwareUrl!.ToString());
        Assert.Equal("bb", info.FirmwareSha256);
        Assert.Equal("https://api.github.com/repos/harisbashir/desk-buddy/releases/latest", h.Requests[0].RequestUri!.ToString());
        Assert.Contains(h.Requests[0].Headers.UserAgent, u => u.Product?.Name == "DeskBuddy");
    }

    [Fact]
    public async Task Updater_SameTag_ReturnsNull()
    {
        var h = new Handler(_ => Json(Release));
        Assert.Null(await new Updater(new HttpClient(h)).CheckAsync(new Version(0, 2, 0)));
        Assert.Null(await new Updater(new HttpClient(h)).CheckAsync(new Version(0, 3, 0)));
    }

    [Fact]
    public async Task Updater_NoReleasesYet_ReturnsNull()
    {
        var h = new Handler(_ => new HttpResponseMessage(HttpStatusCode.NotFound));
        Assert.Null(await new Updater(new HttpClient(h)).CheckAsync(new Version(0, 1, 0)));
    }

    [Theory]
    [InlineData("v0.2.0", "0.2.0")]
    [InlineData("0.1.0-ota", "0.1.0")]
    [InlineData("1.4", "1.4.0")]
    public void ParseVersion_StripsPrefixAndSuffix(string text, string expected) =>
        Assert.Equal(Version.Parse(expected), Updater.ParseVersion(text));

    [Fact]
    public void ParseVersion_Garbage_IsNull() => Assert.Null(Updater.ParseVersion("nightly"));

    [Fact]
    public async Task Download_ChecksDigest()
    {
        var bytes = Encoding.ASCII.GetBytes("firmware image");
        var h = new Handler(_ => new HttpResponseMessage(HttpStatusCode.OK) { Content = new ByteArrayContent(bytes) });
        var up = new Updater(new HttpClient(h));
        var good = Convert.ToHexString(SHA256.HashData(bytes)).ToLowerInvariant();
        Assert.Equal(bytes, await up.DownloadAsync(new Uri("https://example.test/f.bin"), good));
        await Assert.ThrowsAsync<InvalidDataException>(() => up.DownloadAsync(new Uri("https://example.test/f.bin"), new string('0', 64)));
    }
}
