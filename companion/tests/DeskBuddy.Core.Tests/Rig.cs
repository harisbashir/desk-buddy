using DeskBuddy.Core;
using Microsoft.Extensions.Time.Testing;

namespace DeskBuddy.Core.Tests;

/// <summary>A BoardConnection over fake transports and fake time.</summary>
sealed class Rig : IAsyncDisposable
{
    public const string Nonce = "0123456789abcdef0123456789abcdef";
    public static readonly byte[] StoredKey = Enumerable.Range(0, 32).Select(i => (byte)i).ToArray();
    public static string Hello(bool paired) => $$"""{"t":"hello","v":1,"fw":"0.1.0","nonce":"{{Nonce}}","paired":{{(paired ? "true" : "false")}}}""";

    public readonly List<FakeTransport> Transports = new();
    public readonly Queue<FakeTransport> Next = new();
    public readonly MemoryKeyStore Keys = new();
    public readonly FakeTimeProvider Time = new();
    public readonly List<ConnectionStatus> Statuses = new();
    public readonly BoardConnection Conn;
    readonly CancellationTokenSource _cts = new();
    Task? _run;

    public Rig(byte[]? key = null)
    {
        Keys.Key = key;
        Conn = new BoardConnection(() =>
        {
            var t = Next.Count > 0 ? Next.Dequeue() : new FakeTransport();
            lock (Transports) Transports.Add(t);
            return t;
        }, new Config(), Keys, Time);
        Conn.StatusChanged += s => { lock (Statuses) Statuses.Add(s); };
    }

    public FakeTransport Current { get { lock (Transports) return Transports[^1]; } }
    public int Attempts { get { lock (Transports) return Transports.Count; } }
    public void Start() => _run = Conn.RunAsync(_cts.Token);
public CancellationToken Token => _cts.Token;

/// <summary>Starts the connection and walks it to Connected with the stored key.</summary>
public static async Task<Rig> ConnectedAsync()
{
    var rig = new Rig(StoredKey);
    rig.Start();
    await Wait.Until(() => rig.Attempts == 1 && rig.Current.Connected, "connect");
    rig.Current.Board(Hello(true));
    rig.Current.Board("""{"t":"auth_ok"}""");
    await Wait.Until(() => rig.Conn.Status == ConnectionStatus.Connected, "connected");
    return rig;
}

    public async ValueTask DisposeAsync()
    {
        _cts.Cancel();
        if (_run is not null) await Task.WhenAny(_run, Task.Delay(2000));
    }
}
