using System.Security.Cryptography;
using System.Threading.Channels;
using DeskBuddy.Protocol;

namespace DeskBuddy.Core;

public enum OtaResult
{
    /// <summary>The board took the image, rebooted and came back (on the expected version, when one was given).</summary>
    Ok,
    /// <summary>The board refused the image or came back on its old version.</summary>
    Rejected,
    /// <summary>The link dropped or the board stopped answering mid-update; it keeps its old firmware.</summary>
    Interrupted,
    /// <summary>The board accepted the image but didn't come back within <see cref="OtaPusher.RebootTimeout"/>.</summary>
    Timeout,
    /// <summary>Not connected over Wi-Fi: updates need binary frames, which USB doesn't carry.</summary>
    NeedsWifi,
}

/// <summary>Pushes a firmware image over the paired link, one acknowledged chunk at a time (protocol: ota_begin / 0x03 / ota_end).</summary>
public sealed class OtaPusher(TimeProvider? time = null)
{
    public static readonly TimeSpan AckTimeout = TimeSpan.FromSeconds(3);
    public static readonly TimeSpan DoneTimeout = TimeSpan.FromSeconds(20);
    public static readonly TimeSpan RebootTimeout = TimeSpan.FromSeconds(90);
    public const int MaxTries = 5;

    readonly TimeProvider _time = time ?? TimeProvider.System;

    sealed record LinkLost : IncomingMessage;

    public async Task<OtaResult> PushAsync(BoardConnection conn, Stream firmware, IProgress<int>? percent,
        CancellationToken ct, string? expectVersion = null)
    {
        if (conn.Status != ConnectionStatus.Connected) return OtaResult.Interrupted;
        if (!conn.SupportsBinary) return OtaResult.NeedsWifi;

        using var buffer = new MemoryStream();
        await firmware.CopyToAsync(buffer, ct).ConfigureAwait(false);
        var image = buffer.ToArray();
        var sha = Convert.ToHexString(SHA256.HashData(image)).ToLowerInvariant();

        var replies = Channel.CreateUnbounded<IncomingMessage>();
        bool rebooting = false, wentAway = false;
        var back = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        void OnMessage(IncomingMessage m)
        {
            if (m is OtaProgressMessage or OtaDoneMessage or ErrorMessage) replies.Writer.TryWrite(m);
        }
        void OnStatus(ConnectionStatus s)
        {
            if (!rebooting) { if (s != ConnectionStatus.Connected) replies.Writer.TryWrite(new LinkLost()); return; }
            if (s != ConnectionStatus.Connected) wentAway = true;
            else if (wentAway) back.TrySetResult();
        }
        conn.MessageReceived += OnMessage;
        conn.StatusChanged += OnStatus;
        try
        {
            percent?.Report(0);
            if (!await conn.SendAsync(new OtaBegin((uint)image.Length, sha)).ConfigureAwait(false)) return OtaResult.Interrupted;
            switch (await NextAsync(replies.Reader, DoneTimeout, ct).ConfigureAwait(false))
            {
                case OtaProgressMessage: break;
                case ErrorMessage: return OtaResult.Rejected;
                default: return OtaResult.Interrupted;
            }

            for (int offset = 0; offset < image.Length; offset += Frames.MaxOtaChunk)
            {
                var frame = Frames.OtaChunk((uint)offset, image.AsSpan(offset, Math.Min(Frames.MaxOtaChunk, image.Length - offset)));
                var outcome = await SendChunkAsync(conn, frame, replies.Reader, ct).ConfigureAwait(false);
                if (outcome is not null) return outcome.Value;
                percent?.Report((int)Math.Min(99, (long)(offset + frame.Length - 5) * 100 / image.Length));
            }

            // The board reboots right after ota_done, so start watching for the reconnect before sending ota_end.
            rebooting = true;
            if (!await conn.SendAsync(new OtaEnd()).ConfigureAwait(false)) return OtaResult.Interrupted;
            while (true)
            {
                var m = await NextAsync(replies.Reader, DoneTimeout, ct).ConfigureAwait(false);
                if (m is OtaDoneMessage) break;
                if (m is ErrorMessage) return OtaResult.Rejected;
                if (m is null) return wentAway ? await AwaitReturnAsync() : OtaResult.Interrupted;  // ota_done lost as the board rebooted
                // a late chunk ack: keep waiting
            }
            return await AwaitReturnAsync();

            async Task<OtaResult> AwaitReturnAsync()
            {
                using var limit = new CancellationTokenSource(RebootTimeout, _time);
                using var linked = CancellationTokenSource.CreateLinkedTokenSource(ct, limit.Token);
                try { await back.Task.WaitAsync(linked.Token).ConfigureAwait(false); }
                catch (OperationCanceledException) when (!ct.IsCancellationRequested) { return OtaResult.Timeout; }
                if (expectVersion is not null && Updater.ParseVersion(conn.BoardFirmware) != Updater.ParseVersion(expectVersion))
                    return OtaResult.Rejected;
                percent?.Report(100);
                return OtaResult.Ok;
            }
        }
        finally
        {
            conn.MessageReceived -= OnMessage;
            conn.StatusChanged -= OnStatus;
        }
    }

    /// <summary>Sends one chunk and waits for its ack, resending on silence (the board acks a repeat without writing it twice).</summary>
    async Task<OtaResult?> SendChunkAsync(BoardConnection conn, byte[] frame, ChannelReader<IncomingMessage> replies, CancellationToken ct)
    {
        for (int attempt = 0; attempt < MaxTries; attempt++)
        {
            while (replies.TryRead(out var stale))  // acks for an earlier copy we gave up on
                if (stale is LinkLost) return OtaResult.Interrupted;
                else if (stale is ErrorMessage) return OtaResult.Rejected;
            if (!await conn.SendFrameAsync(frame).ConfigureAwait(false)) return OtaResult.Interrupted;
            switch (await NextAsync(replies, AckTimeout, ct).ConfigureAwait(false))
            {
                case OtaProgressMessage: return null;
                case ErrorMessage: return OtaResult.Rejected;
                case LinkLost: return OtaResult.Interrupted;
                case null: continue;  // no ack in time: send the same chunk again
            }
        }
        return OtaResult.Interrupted;
    }

    async Task<IncomingMessage?> NextAsync(ChannelReader<IncomingMessage> reader, TimeSpan timeout, CancellationToken ct)
    {
        using var limit = new CancellationTokenSource(timeout, _time);
        using var linked = CancellationTokenSource.CreateLinkedTokenSource(ct, limit.Token);
        try { return await reader.ReadAsync(linked.Token).ConfigureAwait(false); }
        catch (OperationCanceledException) when (!ct.IsCancellationRequested) { return null; }
    }
}
