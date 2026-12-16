// Dev harness: connect to a real board from Linux or Windows with Core only.
//   dotnet run --project tools/ConnTest -- [--key FILE] [--address HOST[:PORT]] [--serial PORT] [--seconds N]
// --key reads {"key":"<hex>"} (the format tools/fake_companion.py stores); without it the harness
// asks to pair and reads the code from stdin. The key is never written back.
using System.Text.Json;
using DeskBuddy.Core;
using DeskBuddy.Protocol;

string? keyFile = null, address = null, serial = null;
int seconds = 20;
for (int i = 0; i < args.Length - 1; i += 2)
{
    switch (args[i])
    {
        case "--key": keyFile = args[i + 1]; break;
        case "--address": address = args[i + 1]; break;
        case "--serial": serial = args[i + 1]; break;
        case "--seconds": seconds = int.Parse(args[i + 1]); break;
    }
}

var keys = new FileKeyStore(keyFile);
var config = new Config { ManualAddress = address };
Func<ITransport> factory = serial is not null
    ? () => new SerialTransport(serial)
    : address is not null
        ? () => { var (h, p) = Discovery.SplitHostPort(address); return new WsTransport(h, p); }
        : () => new DiscoveringTransport(config, ep => Console.WriteLine($"found: {ep?.ToString() ?? "nothing"}"));

var conn = new BoardConnection(factory, config, keys, TimeProvider.System);
using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(seconds));
conn.StatusChanged += s => Console.WriteLine($"status: {s}{(s == ConnectionStatus.Connected ? $" (fw {conn.BoardFirmware})" : "")}");
conn.Notice += n => Console.WriteLine($"notice: {n}");
conn.MessageReceived += m => Console.WriteLine($"board: {m}");
conn.CommandReceived += c => Console.WriteLine($"cmd: {c}");
conn.PairCodeRequested += s => _ = Task.Run(async () =>
{
    Console.Write($"Enter the code on the board ({s}s): ");
    var line = Console.ReadLine();
    if (int.TryParse(line?.Replace(" ", ""), out var code))
        Console.WriteLine(await conn.PairAsync(code) ? "paired" : "wrong code");
});

var run = conn.RunAsync(cts.Token);
// The board drops a silent session after 15 s; stand in for the stats the real app sends each second.
while (!cts.IsCancellationRequested)
{
    await conn.SendAsync(MediaInfo.Nothing);
    try { await Task.Delay(2000, cts.Token); } catch (OperationCanceledException) { }
}
await run;
Console.WriteLine($"final: {conn.Status}");
return conn.Status == ConnectionStatus.Connected ? 0 : 1;

sealed class FileKeyStore(string? path) : IKeyStore
{
    byte[]? _key = path is null ? null
        : Convert.FromHexString(JsonDocument.Parse(File.ReadAllText(path)).RootElement.GetProperty("key").GetString()!);
    public byte[]? Load() => _key;
    public void Save(byte[] key) { _key = key; Console.WriteLine("key derived (not saved)"); }
    public void Clear() { _key = null; Console.WriteLine("board rejected the key"); }
}
