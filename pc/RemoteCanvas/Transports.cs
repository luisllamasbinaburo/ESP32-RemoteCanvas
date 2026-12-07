// Copyright (c) 2020-2026 Luis Llamas (www.luisllamas.es)
// Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.

using System.Diagnostics;
using System.Net.WebSockets;
using System.Text;

namespace RemoteCanvas;

/// <summary>Where the messages go: the device, or a file.</summary>
public interface ITransport : IAsyncDisposable
{
    Task SendTextAsync(string json, CancellationToken ct = default);
    Task SendBinaryAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default);

    /// <summary>Text messages from the device (hello, buttons, errors). Ends when the connection closes.</summary>
    IAsyncEnumerable<string> ReceiveAsync(CancellationToken ct = default);
}

/// <summary>The real thing: a WebSocket to the device.</summary>
public sealed class WebSocketTransport(ClientWebSocket socket) : ITransport
{
    readonly SemaphoreSlim _sendLock = new(1, 1);   // a WebSocket allows one send at a time

    public static async Task<WebSocketTransport> ConnectAsync(Uri uri, CancellationToken ct = default)
    {
        var socket = new ClientWebSocket();
        socket.Options.KeepAliveInterval = TimeSpan.FromSeconds(10);
        await socket.ConnectAsync(uri, ct);
        return new WebSocketTransport(socket);
    }

    public Task SendTextAsync(string json, CancellationToken ct = default) =>
        SendAsync(Encoding.UTF8.GetBytes(json), WebSocketMessageType.Text, ct);

    public Task SendBinaryAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default) =>
        SendAsync(data, WebSocketMessageType.Binary, ct);

    async Task SendAsync(ReadOnlyMemory<byte> data, WebSocketMessageType type, CancellationToken ct)
    {
        await _sendLock.WaitAsync(ct);
        try { await socket.SendAsync(data, type, true, ct); }
        finally { _sendLock.Release(); }
    }

    public async IAsyncEnumerable<string> ReceiveAsync([System.Runtime.CompilerServices.EnumeratorCancellation] CancellationToken ct = default)
    {
        var buffer = new byte[4096];
        var message = new MemoryStream();
        while (socket.State == WebSocketState.Open)
        {
            ValueWebSocketReceiveResult result;
            try { result = await socket.ReceiveAsync(buffer.AsMemory(), ct); }
            catch (Exception e) when (e is WebSocketException or OperationCanceledException) { yield break; }

            if (result.MessageType == WebSocketMessageType.Close) yield break;
            message.Write(buffer, 0, result.Count);
            if (!result.EndOfMessage) continue;

            if (result.MessageType == WebSocketMessageType.Text)
                yield return Encoding.UTF8.GetString(message.GetBuffer(), 0, (int)message.Length);
            message.SetLength(0);
        }
    }

    public async ValueTask DisposeAsync()
    {
        try
        {
            if (socket.State == WebSocketState.Open)
            {
                using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(2));
                await socket.CloseAsync(WebSocketCloseStatus.NormalClosure, "bye", timeout.Token);
            }
        }
        catch (Exception e) when (e is WebSocketException or OperationCanceledException) { }
        socket.Dispose();
    }
}

/// <summary>
/// Writes every message to a text file instead of sending it, one per line:
/// <c>&lt;milliseconds&gt; T &lt;json&gt;</c> or <c>&lt;milliseconds&gt; B &lt;base64&gt;</c>.
/// tools/simulator replays these files to draw what the device would show.
/// </summary>
public sealed class RecordingTransport : ITransport
{
    readonly StreamWriter _writer;
    readonly Stopwatch _clock = Stopwatch.StartNew();
    readonly Lock _lock = new();

    public RecordingTransport(string path)
    {
        _writer = new StreamWriter(path, false, new UTF8Encoding(false)) { NewLine = "\n", AutoFlush = true };
    }

    public Task SendTextAsync(string json, CancellationToken ct = default)
    {
        Write('T', json.ReplaceLineEndings(" "));
        return Task.CompletedTask;
    }

    public Task SendBinaryAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default)
    {
        Write('B', Convert.ToBase64String(data.Span));
        return Task.CompletedTask;
    }

    void Write(char kind, string payload)
    {
        lock (_lock) _writer.WriteLine($"{_clock.ElapsedMilliseconds} {kind} {payload}");
    }

    public async IAsyncEnumerable<string> ReceiveAsync([System.Runtime.CompilerServices.EnumeratorCancellation] CancellationToken ct = default)
    {
        await Task.CompletedTask;   // a file never answers
        yield break;
    }

    public ValueTask DisposeAsync()
    {
        _writer.Dispose();
        return ValueTask.CompletedTask;
    }
}
