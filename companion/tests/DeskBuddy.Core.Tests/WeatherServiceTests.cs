using System.Net;
using System.Text;
using DeskBuddy.Core;
using Microsoft.Extensions.Time.Testing;

namespace DeskBuddy.Core.Tests;

public class WeatherServiceTests
{
    sealed class Handler(Func<HttpRequestMessage, HttpResponseMessage> respond) : HttpMessageHandler
    {
        public List<Uri> Requests { get; } = new();
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage r, CancellationToken ct)
        {
            lock (Requests) Requests.Add(r.RequestUri!);
            return Task.FromResult(respond(r));
        }
        public int Count(string host) { lock (Requests) return Requests.Count(u => u.Host == host); }
    }

    const string GeoHost = "geocoding-api.open-meteo.com";
    const string ApiHost = "api.open-meteo.com";

    const string Geo = """
    {"results":[
      {"name":"London","latitude":51.5,"longitude":-0.12,"country_code":"GB","country":"United Kingdom","admin1":"England"},
      {"name":"London","latitude":42.98,"longitude":-81.25,"country_code":"CA","country":"Canada","admin1":"Ontario"}]}
    """;

    const string Forecast = """
    {"current":{"temperature_2m":5.14,"weather_code":61,"is_day":0},
     "daily":{"temperature_2m_max":[7.2],"temperature_2m_min":[-1.04]}}
    """;

    static HttpResponseMessage Json(string body) =>
        new(HttpStatusCode.OK) { Content = new StringContent(body, Encoding.UTF8, "application/json") };

    static Handler Ok() => new(r => Json(r.RequestUri!.Host == GeoHost ? Geo : Forecast));

    [Theory]
    [InlineData(0, "clear")]
    [InlineData(1, "partly")]
    [InlineData(2, "partly")]
    [InlineData(3, "cloudy")]
    [InlineData(45, "fog")]
    [InlineData(48, "fog")]
    [InlineData(53, "drizzle")]
    [InlineData(63, "rain")]
    [InlineData(81, "rain")]
    [InlineData(73, "snow")]
    [InlineData(86, "snow")]
    [InlineData(95, "storm")]
    [InlineData(99, "storm")]
    [InlineData(42, "cloudy")]
    public void Kind_MapsWmoCodes(int code, string kind) => Assert.Equal(kind, WeatherService.Kind(code));

    [Fact]
    public async Task Refresh_GeocodesThenReadsForecast()
    {
        var h = Ok();
        var svc = new WeatherService(new HttpClient(h), new Config { City = "London", Fahrenheit = false }, new FakeTimeProvider());
        Assert.True(await svc.RefreshAsync(CancellationToken.None));
        var wx = svc.Current!;
        Assert.Equal(5.14f, wx.Temp, 0.01f);
        Assert.Equal(7.2f, wx.Hi, 0.01f);
        Assert.Equal(-1.04f, wx.Lo, 0.01f);
        Assert.Equal("rain", wx.Kind);
        Assert.False(wx.Day);
        Assert.Equal("London", wx.Place);
        var f = h.Requests.Single(u => u.Host == ApiHost).Query;
        Assert.Contains("latitude=51.5", f);
        Assert.Contains("longitude=-0.12", f);
        Assert.DoesNotContain("fahrenheit", f);
    }

    [Fact]
    public async Task Refresh_CountryAfterCommaPicksMatch_AndFahrenheit()
    {
        var h = Ok();
        var svc = new WeatherService(new HttpClient(h), new Config { City = "London, Ontario", Fahrenheit = true }, new FakeTimeProvider());
        Assert.True(await svc.RefreshAsync(CancellationToken.None));
        Assert.Contains("name=London&", h.Requests.Single(u => u.Host == GeoHost).Query);
        var f = h.Requests.Single(u => u.Host == ApiHost).Query;
        Assert.Contains("latitude=42.98", f);
        Assert.Contains("temperature_unit=fahrenheit", f);
    }

    [Fact]
    public async Task Refresh_GeocodesOnce()
    {
        var h = Ok();
        var svc = new WeatherService(new HttpClient(h), new Config { City = "London" }, new FakeTimeProvider());
        await svc.RefreshAsync(CancellationToken.None);
        await svc.RefreshAsync(CancellationToken.None);
        Assert.Equal(1, h.Count(GeoHost));
        Assert.Equal(2, h.Count(ApiHost));
    }

    [Fact]
    public async Task NoCity_NoRequests_NoWeather()
    {
        var h = Ok();
        var svc = new WeatherService(new HttpClient(h), new Config { City = "  " }, new FakeTimeProvider());
        Assert.False(await svc.RefreshAsync(CancellationToken.None));
        Assert.Null(svc.Current);
        Assert.Empty(h.Requests);
    }

    [Fact]
    public async Task UnknownCity_NoWeather()
    {
        var h = new Handler(r => Json(r.RequestUri!.Host == GeoHost ? "{}" : Forecast));
        var svc = new WeatherService(new HttpClient(h), new Config { City = "Nowhereville" }, new FakeTimeProvider());
        Assert.False(await svc.RefreshAsync(CancellationToken.None));
        Assert.Null(svc.Current);
        Assert.Equal(0, h.Count(ApiHost));
    }

    [Fact]
    public async Task ServerError_KeepsLastWeather()
    {
        bool fail = false;
        var h = new Handler(r => fail ? new HttpResponseMessage(HttpStatusCode.ServiceUnavailable)
                                      : Json(r.RequestUri!.Host == GeoHost ? Geo : Forecast));
        var svc = new WeatherService(new HttpClient(h), new Config { City = "London" }, new FakeTimeProvider());
        await svc.RefreshAsync(CancellationToken.None);
        fail = true;
        Assert.False(await svc.RefreshAsync(CancellationToken.None));
        Assert.NotNull(svc.Current);
    }

    [Fact]
    public async Task FetchedAt_IsTheLastSuccessfulFetch()
    {
        bool fail = false;
        var h = new Handler(r => fail ? new HttpResponseMessage(HttpStatusCode.ServiceUnavailable)
                                      : Json(r.RequestUri!.Host == GeoHost ? Geo : Forecast));
        var time = new FakeTimeProvider();
        var svc = new WeatherService(new HttpClient(h), new Config { City = "London" }, time);
        Assert.Null(svc.FetchedAt);
        await svc.RefreshAsync(CancellationToken.None);
        var first = time.GetUtcNow();
        Assert.Equal(first, svc.FetchedAt);
        time.Advance(TimeSpan.FromMinutes(30));
        fail = true;
        await svc.RefreshAsync(CancellationToken.None);
        Assert.Equal(first, svc.FetchedAt);
    }

    [Fact]
    public async Task Reconfigure_NewCity_ClearsAndRefetches()
    {
        var h = Ok();
        var config = new Config { City = "London" };
        var time = new FakeTimeProvider();
        var svc = new WeatherService(new HttpClient(h), config, time);
        int changed = 0;
        svc.Changed += () => Interlocked.Increment(ref changed);
        using var cts = new CancellationTokenSource();
        var run = svc.RunAsync(cts.Token);
        await Wait.Until(() => Volatile.Read(ref changed) == 1, "first weather");
        config.City = "";
        svc.Reconfigure();
        await Wait.Until(() => Volatile.Read(ref changed) == 2, "cleared");
        Assert.Null(svc.Current);
        config.City = "London";
        svc.Reconfigure();
        await Wait.Until(() => Volatile.Read(ref changed) == 3, "refetched");
        Assert.Equal(2, h.Count(GeoHost));
        cts.Cancel();
        await run;
    }

    [Fact]
    public async Task Run_RefreshesEveryFifteenMinutes()
    {
        var h = Ok();
        var time = new FakeTimeProvider();
        var svc = new WeatherService(new HttpClient(h), new Config { City = "London" }, time);
        using var cts = new CancellationTokenSource();
        var run = svc.RunAsync(cts.Token);
        await Wait.Until(() => h.Count(ApiHost) == 1, "first fetch");
        time.Advance(TimeSpan.FromMinutes(14));
        await Task.Delay(50);
        Assert.Equal(1, h.Count(ApiHost));
        time.Advance(TimeSpan.FromMinutes(1));
        await Wait.Until(() => h.Count(ApiHost) == 2, "second fetch");
        cts.Cancel();
        await run;
    }
}
