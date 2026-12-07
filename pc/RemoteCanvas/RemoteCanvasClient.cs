// Copyright (c) 2020-2026 Luis Llamas (www.luisllamas.es)
// Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.

using System.Buffers.Binary;
using System.Text;
using System.Text.Json;

namespace RemoteCanvas;

public enum TextAlign { Left, Center, Right }

/// <summary>A button event from the device: button "A" or "B", action "click" or "hold".</summary>
public readonly record struct ButtonEvent(string Button, string Action);

/// <summary>
/// Draws on a RemoteCanvas device. Drawing calls are queued; <see cref="PushAsync"/> sends them
/// (in as few WebSocket messages as possible) and shows the result on the screen at once.
/// </summary>
/// <example>
/// await using var canvas = await RemoteCanvasClient.ConnectAsync("remotecanvas.local");
/// canvas.Clear();
/// canvas.Circle(canvas.Width / 2, canvas.Height / 2, 30, Color.Orange, fill: true);
/// await canvas.PushAsync();
/// </example>
public sealed class RemoteCanvasClient : IAsyncDisposable
{
    public const int DefaultPort = 81;
    const int ImageHeader = 10;
    const int JsonBatchLimit = 8000;   // bytes of JSON per message: the device parses each one in RAM

    readonly ITransport _transport;
    readonly List<string> _queue = [];
    readonly CancellationTokenSource _stop = new();
    readonly TaskCompletionSource _hello = new(TaskCreationOptions.RunContinuationsAsynchronously);
    Task _receiver = Task.CompletedTask;

    /// <summary>Canvas size in pixels, as reported by the device.</summary>
    public int Width { get; private set; }
    public int Height { get; private set; }

    /// <summary>Largest WebSocket message the device accepts, in bytes.</summary>
    public int MaxMessage { get; private set; } = 15 * 1024;

    /// <summary>Raised from a background thread when a button on the device is clicked or held.</summary>
    public event Action<ButtonEvent>? Button;

    /// <summary>Raised when the device rejects a message (bad JSON, unknown command...).</summary>
    public event Action<string>? DeviceError;

    RemoteCanvasClient(ITransport transport, int width, int height)
    {
        _transport = transport;
        Width = width;
        Height = height;
    }

    /// <summary>Connects to a device and waits for its "hello" (canvas size).</summary>
    public static async Task<RemoteCanvasClient> ConnectAsync(string host, int port = DefaultPort, CancellationToken ct = default)
    {
        var transport = await WebSocketTransport.ConnectAsync(new Uri($"ws://{host}:{port}/"), ct);
        var client = new RemoteCanvasClient(transport, 0, 0);
        client._receiver = Task.Run(client.ReceiveLoop);

        var timeout = Task.Delay(TimeSpan.FromSeconds(5), ct);
        if (await Task.WhenAny(client._hello.Task, timeout) == timeout)
        {
            await client.DisposeAsync();
            throw new TimeoutException($"{host}:{port} accepted the connection but did not say hello");
        }
        return client;
    }

    /// <summary>Writes the messages to a file instead of a device (see tools/simulator).</summary>
    public static RemoteCanvasClient Record(string path, int width = 135, int height = 240) =>
        new(new RecordingTransport(path), width, height);

    async Task ReceiveLoop()
    {
        await foreach (string text in _transport.ReceiveAsync(_stop.Token))
        {
            try
            {
                using var doc = JsonDocument.Parse(text);
                var root = doc.RootElement;
                switch (root.GetProperty("event").GetString())
                {
                    case "hello":
                        Width = root.GetProperty("width").GetInt32();
                        Height = root.GetProperty("height").GetInt32();
                        if (root.TryGetProperty("maxMessage", out var max)) MaxMessage = max.GetInt32();
                        _hello.TrySetResult();
                        break;
                    case "button":
                        Button?.Invoke(new ButtonEvent(root.GetProperty("button").GetString() ?? "",
                                                       root.GetProperty("action").GetString() ?? ""));
                        break;
                    case "error":
                        DeviceError?.Invoke(root.GetProperty("message").GetString() ?? "");
                        break;
                }
            }
            catch (Exception e) when (e is JsonException or KeyNotFoundException or InvalidOperationException)
            {
                DeviceError?.Invoke($"unexpected message from the device: {text}");
            }
        }
    }

    // ------------------------------------------------------------------ drawing (queued)

    public void Clear(Color? color = null) => Add("clear", w => Col(w, color ?? Color.Black));

    public void Pixel(int x, int y, Color color) => Add("pixel", w => { Num(w, "x", x); Num(w, "y", y); Col(w, color); });

    /// <summary>A line. Wider than 1 pixel it is anti-aliased and has round ends.</summary>
    public void Line(double x0, double y0, double x1, double y1, Color color, double width = 1) => Add("line", w =>
    {
        Num(w, "x0", x0); Num(w, "y0", y0); Num(w, "x1", x1); Num(w, "y1", y1); Col(w, color);
        if (width > 1) Num(w, "width", width);
    });

    public void Rect(double x, double y, double width, double height, Color color, bool fill = false, int radius = 0) => Add("rect", w =>
    {
        Num(w, "x", x); Num(w, "y", y); Num(w, "w", width); Num(w, "h", height); Col(w, color);
        if (fill) w.WriteBoolean("fill", true);
        if (radius > 0) Num(w, "radius", radius);
    });

    public void Circle(double x, double y, double r, Color color, bool fill = false) => Add("circle", w =>
    {
        Num(w, "x", x); Num(w, "y", y); Num(w, "r", r); Col(w, color);
        if (fill) w.WriteBoolean("fill", true);
    });

    public void Triangle(double x0, double y0, double x1, double y1, double x2, double y2, Color color, bool fill = false) => Add("triangle", w =>
    {
        Num(w, "x0", x0); Num(w, "y0", y0); Num(w, "x1", x1); Num(w, "y1", y1); Num(w, "x2", x2); Num(w, "y2", y2);
        Col(w, color);
        if (fill) w.WriteBoolean("fill", true);
    });

    /// <summary>Text with the built-in 6x8 font. size multiplies it (1..8). y is the top of the text.</summary>
    public void Text(double x, double y, string text, Color color, int size = 1, TextAlign align = TextAlign.Left) => Add("text", w =>
    {
        Num(w, "x", x); Num(w, "y", y); w.WriteString("text", text); Col(w, color);
        if (size != 1) Num(w, "size", size);
        if (align != TextAlign.Left) w.WriteString("align", align.ToString().ToLowerInvariant());
    });

    /// <summary>Screen brightness, 0..255. Takes effect right away (no push needed, but it is queued).</summary>
    public void Brightness(int value) => Add("brightness", w => Num(w, "value", Math.Clamp(value, 0, 255)));

    /// <summary>Sends everything drawn since the last push and shows it on the screen.</summary>
    public Task PushAsync(CancellationToken ct = default)
    {
        _queue.Add("{\"cmd\":\"push\"}");
        return FlushQueueAsync(ct);
    }

    /// <summary>
    /// Draws an RGB565 image (width * height pixels, row by row) at x, y. Big images are split into
    /// horizontal strips that fit in one message. With push, the screen is updated after the last strip.
    /// Queued drawing commands are sent first, so the order is kept.
    /// </summary>
    public async Task DrawImageAsync(int x, int y, int width, int height, ReadOnlyMemory<ushort> rgb565, bool push = true, CancellationToken ct = default)
    {
        if (rgb565.Length < width * height) throw new ArgumentException("not enough pixels for the image size", nameof(rgb565));
        if (_queue.Count > 0) await FlushQueueAsync(ct);

        int rowsPerStrip = Math.Max(1, (MaxMessage - ImageHeader) / (width * 2));
        for (int row = 0; row < height; row += rowsPerStrip)
        {
            int rows = Math.Min(rowsPerStrip, height - row);
            var message = new byte[ImageHeader + width * rows * 2];
            message[0] = 1;                                    // image block
            message[1] = (byte)(push && row + rows >= height ? 1 : 0);
            BinaryPrimitives.WriteUInt16LittleEndian(message.AsSpan(2), (ushort)x);
            BinaryPrimitives.WriteUInt16LittleEndian(message.AsSpan(4), (ushort)(y + row));
            BinaryPrimitives.WriteUInt16LittleEndian(message.AsSpan(6), (ushort)width);
            BinaryPrimitives.WriteUInt16LittleEndian(message.AsSpan(8), (ushort)rows);

            var pixels = rgb565.Span.Slice(row * width, rows * width);
            for (int i = 0; i < pixels.Length; i++)
                BinaryPrimitives.WriteUInt16LittleEndian(message.AsSpan(ImageHeader + i * 2), pixels[i]);

            await _transport.SendBinaryAsync(message, ct);
        }
    }

    // Sends the queued commands packed into JSON arrays that fit in one message each
    async Task FlushQueueAsync(CancellationToken ct)
    {
        string[] commands = [.. _queue];
        _queue.Clear();
        var batch = new StringBuilder("[");
        foreach (string cmd in commands)
        {
            if (batch.Length > 1 && batch.Length + cmd.Length + 2 > JsonBatchLimit)
            {
                await _transport.SendTextAsync(batch.Append(']').ToString(), ct);
                batch.Clear().Append('[');
            }
            if (batch.Length > 1) batch.Append(',');
            batch.Append(cmd);
        }
        await _transport.SendTextAsync(batch.Append(']').ToString(), ct);
    }

    // ------------------------------------------------------------------ JSON helpers

    void Add(string name, Action<Utf8JsonWriter> write)
    {
        using var stream = new MemoryStream();
        using (var w = new Utf8JsonWriter(stream))
        {
            w.WriteStartObject();
            w.WriteString("cmd", name);
            write(w);
            w.WriteEndObject();
        }
        _queue.Add(Encoding.UTF8.GetString(stream.GetBuffer(), 0, (int)stream.Length));
    }

    // Coordinates go as integers: the device rounds anyway and the messages stay short
    static void Num(Utf8JsonWriter w, string name, double value) => w.WriteNumber(name, (long)Math.Round(value));
    static void Col(Utf8JsonWriter w, Color color) => w.WriteString("color", color.ToHex());

    public async ValueTask DisposeAsync()
    {
        _stop.Cancel();
        await _transport.DisposeAsync();
        try { await _receiver; } catch (OperationCanceledException) { }
        _stop.Dispose();
    }
}
