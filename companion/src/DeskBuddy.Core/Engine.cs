using DeskBuddy.Protocol;

namespace DeskBuddy.Core;

/// <summary>Feeds the board: stats once a second while connected.</summary>
public sealed class Engine
{
    static readonly TimeSpan StatsInterval = TimeSpan.FromSeconds(1);

    readonly BoardConnection _conn;
    readonly IStatsSource _stats;
    readonly Config _config;
    readonly TimeProvider _time;

    public Engine(BoardConnection conn, IStatsSource stats, Config config, TimeProvider time)
    {
        _conn = conn;
        _stats = stats;
        _config = config;
        _time = time;
    }

    public async Task RunAsync(CancellationToken ct)
    {
        while (!ct.IsCancellationRequested)
        {
            try { await Task.Delay(StatsInterval, _time, ct).ConfigureAwait(false); }
            catch (OperationCanceledException) { return; }
            if (_conn.Status != ConnectionStatus.Connected) continue;
            PcStats s;
            try { s = _stats.Read(); }
            catch (Exception) { continue; }  // a sensor hiccup skips one tick
            await _conn.SendAsync(s).ConfigureAwait(false);
        }
    }
}
