using DeskBuddy.Protocol;

namespace DeskBuddy.Core.Bambu;

/// <summary>What the client needs to reach the printer. Region is "global" or "china"; an empty token means signed out.</summary>
public sealed record BambuLogin(string Uid, string AccessToken, string Serial, string Region);

public enum MqttConnectResult { Ok, AuthFailed, Failed }

/// <summary>One MQTT session over TLS to Bambu's broker; a new one is made for every attempt.</summary>
public interface IBambuMqtt : IAsyncDisposable
{
    event Action<string>? Message;
    /// <summary>Raised when an established session drops.</summary>
    event Action? Disconnected;
    Task<MqttConnectResult> ConnectAsync(string host, string username, string password, CancellationToken ct);
    Task SubscribeAsync(string topic, CancellationToken ct);
    Task PublishAsync(string topic, string payload, CancellationToken ct);
}

public interface IBambuSource
{
    BambuStatus Current { get; }
    event Action<BambuStatus>? Changed;
}

/// <summary>
/// Watches the Bambu printer through Bambu's cloud broker (read-only): asks for a full report on connect
/// and whenever the printer goes quiet, and calls it off when nobody answers.
/// </summary>
public sealed class BambuClient : IBambuSource
{
    static readonly TimeSpan RetryMin = TimeSpan.FromSeconds(10);
    static readonly TimeSpan RetryMax = TimeSpan.FromMinutes(10);  // dead tokens and repeated drops back off to this
    static readonly TimeSpan Quiet = TimeSpan.FromSeconds(330);     // no report this long: ask for a full one
    static readonly TimeSpan PushallEvery = TimeSpan.FromMinutes(5);  // Bambu's limit on full reports
    static readonly TimeSpan Answer = TimeSpan.FromSeconds(30);     // full report unanswered this long: printer is off
    static readonly TimeSpan Tick = TimeSpan.FromSeconds(1);
    const string Pushall = """{"pushing":{"sequence_id":"0","command":"pushall"}}""";

    readonly Func<IBambuMqtt> _mqtt;
    readonly Func<BambuLogin?> _login;
    readonly TimeProvider _time;
    readonly object _lock = new();
    readonly BambuModel _model = new();
    BambuStatus _current = BambuStatus.NotSetUp;
    TaskCompletionSource _wake = new(TaskCreationOptions.RunContinuationsAsynchronously);
    DateTimeOffset? _lastReport;

    public BambuClient(Func<IBambuMqtt> mqtt, Func<BambuLogin?> login, TimeProvider time)
    {
        _mqtt = mqtt;
        _login = login;
        _time = time;
    }

    public event Action<BambuStatus>? Changed;

    public BambuStatus Current { get { lock (_lock) return _current; } }

    /// <summary>Call after sign-in, sign-out, a token refresh or a different printer.</summary>
    public void Reconfigure()
    {
        lock (_lock) _wake.TrySetResult();
    }

    public async Task RunAsync(CancellationToken ct)
    {
        var retry = RetryMin;
        try
        {
            while (!ct.IsCancellationRequested)
            {
                TakeWake();
                if (_login() is not { } login || string.IsNullOrEmpty(login.Serial))
                {
                    Update(m => m.Reset());
                    await WaitAsync(Timeout.InfiniteTimeSpan, null, ct).ConfigureAwait(false);
                    continue;
                }
                if (string.IsNullOrEmpty(login.AccessToken))
                {
                    // A printer is picked but Bambu signed us out: say so until there is a token again.
                    Update(m => { m.SetOffline(); m.SetTokenExpired(true); });
                    await WaitAsync(Timeout.InfiniteTimeSpan, null, ct).ConfigureAwait(false);
                    continue;
                }
                if (Current.Phase == BambuPhase.NotSetUp) Update(m => m.SetOffline());

                var result = await SessionAsync(login, ct).ConfigureAwait(false);
                if (result == Outcome.Reconfigured) { retry = RetryMin; continue; }
                if (result == Outcome.AuthFailed)
                {
                    Update(m => { m.SetOffline(); m.SetTokenExpired(true); });
                    await WaitAsync(RetryMax, null, ct).ConfigureAwait(false);
                    continue;
                }
                if (result == Outcome.Dropped) retry = RetryMin;  // it was up: start the backoff over
                Update(m => { var expired = m.Status.TokenExpired; m.SetOffline(); m.SetTokenExpired(expired); });
                await WaitAsync(retry, null, ct).ConfigureAwait(false);
                retry = retry * 2 > RetryMax ? RetryMax : retry * 2;
            }
        }
        catch (OperationCanceledException) { }
    }

    enum Outcome { Failed, AuthFailed, Dropped, Reconfigured }

    async Task<Outcome> SessionAsync(BambuLogin login, CancellationToken ct)
    {
        var dropped = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var mqtt = _mqtt();
        mqtt.Message += OnMessage;
        mqtt.Disconnected += () => dropped.TrySetResult();
        try
        {
            MqttConnectResult r;
            try { r = await mqtt.ConnectAsync(Host(login.Region), "u_" + login.Uid, login.AccessToken, ct).ConfigureAwait(false); }
            catch (Exception e) when (e is not OperationCanceledException) { r = MqttConnectResult.Failed; }
            if (r == MqttConnectResult.AuthFailed) return Outcome.AuthFailed;
            if (r != MqttConnectResult.Ok) return Outcome.Failed;

            lock (_lock) _lastReport = null;
            Update(m => m.SetTokenExpired(false));
            var request = $"device/{login.Serial}/request";
            await mqtt.SubscribeAsync($"device/{login.Serial}/report", ct).ConfigureAwait(false);
            var lastPushall = _time.GetUtcNow();
            DateTimeOffset? awaiting = lastPushall;  // a full report we're waiting on
            await mqtt.PublishAsync(request, Pushall, ct).ConfigureAwait(false);

            while (true)
            {
                if (await WaitAsync(Tick, dropped.Task, ct).ConfigureAwait(false) is { } woke)
                    return woke == dropped.Task ? Outcome.Dropped : Outcome.Reconfigured;
                var now = _time.GetUtcNow();
                DateTimeOffset? last;
                lock (_lock) last = _lastReport;
                if (awaiting is { } a && last >= a) awaiting = null;
                if (awaiting is { } w && now - w >= Answer)
                {
                    awaiting = null;
                    Update(m => m.SetOffline());  // the broker is up but the printer didn't answer
                }
                if ((last is null || now - last >= Quiet) && now - lastPushall >= PushallEvery)
                {
                    lastPushall = now;
                    awaiting ??= now;
                    await mqtt.PublishAsync(request, Pushall, ct).ConfigureAwait(false);
                }
            }
        }
        catch (Exception e) when (e is not OperationCanceledException) { return Outcome.Dropped; }
        finally
        {
            mqtt.Message -= OnMessage;
            try { await mqtt.DisposeAsync().ConfigureAwait(false); } catch (Exception) { }
        }
    }

    static string Host(string region) =>
        string.Equals(region, "china", StringComparison.OrdinalIgnoreCase) ? "cn.mqtt.bambulab.com" : "us.mqtt.bambulab.com";

    void OnMessage(string json)
    {
        lock (_lock) _lastReport = _time.GetUtcNow();
        Update(m => m.Merge(json));
    }

    void Update(Action<BambuModel> change)
    {
        BambuStatus now;
        lock (_lock)
        {
            change(_model);
            now = _model.Status;
            if (now == _current) return;
            _current = now;
        }
        Changed?.Invoke(now);
    }

    void TakeWake()
    {
        lock (_lock)
            if (_wake.Task.IsCompleted) _wake = new(TaskCreationOptions.RunContinuationsAsynchronously);
    }

    /// <summary>Waits for the delay; returns early with the task that woke it (Reconfigure or <paramref name="also"/>).</summary>
    async Task<Task?> WaitAsync(TimeSpan delay, Task? also, CancellationToken ct)
    {
        Task wake;
        lock (_lock) wake = _wake.Task;
        using var stop = CancellationTokenSource.CreateLinkedTokenSource(ct);
        var sleep = Task.Delay(delay, _time, stop.Token);
        var tasks = also is null ? new[] { sleep, wake } : new[] { sleep, wake, also };
        var done = await Task.WhenAny(tasks).ConfigureAwait(false);
        stop.Cancel();
        ct.ThrowIfCancellationRequested();
        return done == sleep ? null : done;
    }
}
