using DeskBuddy.Protocol;

namespace DeskBuddy.Core;

/// <summary>
/// Keeps one session with the board alive: connects, authenticates with the stored key or asks to
/// pair, raises board commands, and reconnects with backoff when the link drops.
/// </summary>
public sealed class BoardConnection
{
    static readonly TimeSpan[] Backoff =
        { TimeSpan.FromSeconds(1), TimeSpan.FromSeconds(2), TimeSpan.FromSeconds(5), TimeSpan.FromSeconds(10), TimeSpan.FromSeconds(30) };
    static readonly TimeSpan PairTimeout = TimeSpan.FromSeconds(10);
    const string ClientName = "DeskBuddy for Windows";

    readonly Func<ITransport> _factory;
    readonly Config _config;
    readonly IKeyStore _keys;
    readonly TimeProvider _time;
    readonly SemaphoreSlim _sendLock = new(1, 1);
    readonly object _gate = new();

    ITransport? _transport;
    CancellationTokenSource? _session;
    string? _boardNonce;
    TaskCompletionSource<bool>? _pairing;
    string? _pairClientNonce;
    int? _pairCode;
    bool _pairRequested;
    bool _authed;

    public BoardConnection(Func<ITransport> factory, Config config, IKeyStore keys, TimeProvider time)
    {
        _factory = factory;
        _config = config;
        _keys = keys;
        _time = time;
    }

    public ConnectionStatus Status { get; private set; } = ConnectionStatus.Searching;
    public string? BoardFirmware { get; private set; }
    public bool SupportsBinary => _transport?.SupportsBinary ?? false;

    public event Action<ConnectionStatus>? StatusChanged;
    public event Action<Command>? CommandReceived;
    /// <summary>The board shows a pairing code for this many seconds.</summary>
    public event Action<int>? PairCodeRequested;
    /// <summary>Every message after authentication other than commands (state, OTA progress, errors).</summary>
    public event Action<IncomingMessage>? MessageReceived;
    /// <summary>Something the person should know that needs no action from the app, e.g. pairing lockout.</summary>
    public event Action<string>? Notice;

    public async Task RunAsync(CancellationToken ct)
    {
        int attempt = 0;
        while (!ct.IsCancellationRequested)
        {
            SetStatus(ConnectionStatus.Connecting);
            var transport = _factory();
            using var session = CancellationTokenSource.CreateLinkedTokenSource(ct);
            lock (_gate) _session = session;
            bool restart = false;
            try
            {
                await transport.ConnectAsync(session.Token).ConfigureAwait(false);
                lock (_gate) { _transport = transport; _authed = false; _pairRequested = false; _boardNonce = null; }
                await foreach (var m in transport.ReadAsync(session.Token).ConfigureAwait(false))
                {
                    if (m.Text is null) continue;
                    await HandleAsync(Codec.Decode(m.Text)).ConfigureAwait(false);
                    if (_authed) attempt = 0;
                }
            }
            catch (OperationCanceledException) when (ct.IsCancellationRequested) { }
            catch (OperationCanceledException) when (session.IsCancellationRequested) { restart = true; }
            catch (Exception) { /* dropped or refused: fall through to backoff */ }
            finally
            {
                lock (_gate) { _transport = null; _authed = false; _session = null; }
                _pairing?.TrySetResult(false);
                await transport.DisposeAsync().ConfigureAwait(false);
            }
            if (ct.IsCancellationRequested) break;
            if (restart) { attempt = 0; continue; }
            var wait = Backoff[Math.Min(attempt, Backoff.Length - 1)];
            attempt++;
            // The retry timer starts before Offline is announced, so whoever sees Offline sees the full wait.
            var delay = Task.Delay(wait, _time, ct);
            SetStatus(ConnectionStatus.Offline);
            try { await delay.ConfigureAwait(false); }
            catch (OperationCanceledException) { break; }
        }
    }

    /// <summary>Drops the current session and connects again at once (e.g. after the address changed).</summary>
    public void Reconnect()
    {
        lock (_gate) _session?.Cancel();
    }

    /// <summary>Forgets this PC's key and reconnects, so the board offers pairing again.</summary>
    public void Unpair()
    {
        _keys.Clear();
        Reconnect();
    }

    /// <summary>Confirms the code the board shows. True when the board accepted it and the key is stored.</summary>
    public async Task<bool> PairAsync(int code)
    {
        TaskCompletionSource<bool> tcs;
        string nonce;
        lock (_gate)
        {
            if (_transport is null || _boardNonce is null) return false;
            nonce = Pairing.NewNonce();
            tcs = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
            _pairing = tcs;
            _pairClientNonce = nonce;
            _pairCode = code;
        }
        var key = Pairing.DeriveKey(code, nonce);
        await SendRawAsync(Codec.Encode(new PairConfirm(nonce, Pairing.Mac(key, _boardNonce!)))).ConfigureAwait(false);
        using var timeout = new CancellationTokenSource(PairTimeout, _time);
        using (timeout.Token.Register(() => tcs.TrySetResult(false)))
            return await tcs.Task.ConfigureAwait(false);
    }

    /// <summary>Sends a protocol message once authenticated. False when there is no session to send on.</summary>
    public Task<bool> SendAsync(object message) => _authed ? SendRawAsync(Codec.Encode(message)) : Task.FromResult(false);

    /// <summary>Sends a binary frame (art, icon, OTA chunk). False over USB or without a session.</summary>
    public async Task<bool> SendFrameAsync(byte[] frame)
    {
        var t = _transport;
        if (!_authed || t is null || !t.SupportsBinary) return false;
        await _sendLock.WaitAsync().ConfigureAwait(false);
        try { await t.SendBinaryAsync(frame).ConfigureAwait(false); return true; }
        catch (Exception) { return false; }
        finally { _sendLock.Release(); }
    }

    async Task<bool> SendRawAsync(string json)
    {
        var t = _transport;
        if (t is null) return false;
        await _sendLock.WaitAsync().ConfigureAwait(false);
        try { await t.SendTextAsync(json).ConfigureAwait(false); return true; }
        catch (Exception) { return false; }
        finally { _sendLock.Release(); }
    }

    async Task HandleAsync(IncomingMessage msg)
    {
        switch (msg)
        {
            case HelloMessage h:
                // A hello mid-session means the board restarted under a link that stayed up (USB):
                // report a reconnect so listeners resend state and an update sees the reboot. Stay
                // authenticated meanwhile, so an "unauthorized" for a line sent during the restart
                // isn't taken as a forgotten key.
                if (_authed) SetStatus(ConnectionStatus.Connecting);
                _boardNonce = h.Nonce;
                BoardFirmware = h.Fw;
                await SendRawAsync(Codec.Encode(new ClientHello(ClientName, Version))).ConfigureAwait(false);
                if (_keys.Load() is { } key)
                    await SendRawAsync(Codec.Encode(new AuthRequest(Pairing.Mac(key, h.Nonce)))).ConfigureAwait(false);
                else
                    await RequestPairingAsync().ConfigureAwait(false);
                return;
            case AuthOkMessage:
                _authed = true;
                SetStatus(ConnectionStatus.Connected);
                return;
            case PairedMessage when _pairing is { } p:
                _keys.Save(Pairing.DeriveKey(_pairCode!.Value, _pairClientNonce!));
                _authed = true;
                SetStatus(ConnectionStatus.Connected);
                p.TrySetResult(true);
                return;
            case PairCodeMessage pc:
                PairCodeRequested?.Invoke(pc.ExpiresS);
                return;
            case ErrorMessage { Code: "unauthorized" } when _pairing is { Task.IsCompleted: false } p:
                p.TrySetResult(false);
                return;
            case ErrorMessage { Code: "unauthorized" } when !_authed:
                _keys.Clear();
                await RequestPairingAsync().ConfigureAwait(false);
                return;
            case ErrorMessage { Code: "try_later" }:
                Notice?.Invoke("Too many wrong pairing codes. Try again in a few minutes.");
                return;
            case ErrorMessage { Code: "busy" }:
                Notice?.Invoke("Another computer is connected to Desk Buddy.");
                return;
            case CmdMessage c when _authed:
                CommandReceived?.Invoke(c.Command);
                return;
            default:
                if (_authed) MessageReceived?.Invoke(msg);
                return;
        }
    }

    async Task RequestPairingAsync()
    {
        SetStatus(ConnectionStatus.NeedsPairing);
        if (_pairRequested) return;
        _pairRequested = true;
        await SendRawAsync(Codec.Encode(new PairRequest(ClientName))).ConfigureAwait(false);
    }

    void SetStatus(ConnectionStatus s)
    {
        if (Status == s) return;
        Status = s;
        StatusChanged?.Invoke(s);
    }

    static string Version =>
        typeof(BoardConnection).Assembly.GetName().Version?.ToString(3) ?? "0.0.0";
}
