namespace DeskBuddy.Core;

/// <summary>One whole message from the board: text (JSON) or a binary frame.</summary>
public sealed record TransportMessage(string? Text, byte[]? Binary);

/// <summary>A single connection to the board. Dispose ends it; a new connection needs a new transport.</summary>
public interface ITransport : IAsyncDisposable
{
    /// <summary>False for USB serial, which carries JSON lines only.</summary>
    bool SupportsBinary { get; }
    Task ConnectAsync(CancellationToken ct);
    Task SendTextAsync(string json);
    Task SendBinaryAsync(byte[] frame);
    /// <summary>Messages until the link closes; ends or throws when it drops.</summary>
    IAsyncEnumerable<TransportMessage> ReadAsync(CancellationToken ct);
}

/// <summary>Where the pairing key lives (DPAPI on Windows, memory in tests).</summary>
public interface IKeyStore
{
    byte[]? Load();
    void Save(byte[] key);
    void Clear();
}
