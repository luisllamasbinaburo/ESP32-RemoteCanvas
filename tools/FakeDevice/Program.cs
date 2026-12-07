// Copyright (c) 2020-2026 Luis Llamas (www.luisllamas.es)
// Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.

// A stand-in for the device, to work on the web page or a client without hardware.
// It serves RemoteCanvas/web/index.html, speaks the WebSocket side of the protocol (hello, button
// events) and writes every message it gets to a recording that tools/simulator turns into images.
//
//   dotnet run -- [--record recording.txt] [--size WxH] [--http 8080] [--ws 8081]
//
// Then open http://localhost:8080/ or run a demo against localhost:8081.
// Keys: a / b = click button A / B, A / B = hold, q = quit.

using System.Net;
using System.Net.WebSockets;
using System.Text;
using RemoteCanvas;

string recordPath = "recording.txt";
int width = 135, height = 240, httpPort = 8080, wsPort = 8081;
for (int i = 0; i < args.Length; i++)
{
    switch (args[i])
    {
        case "--record": recordPath = args[++i]; break;
        case "--http": httpPort = int.Parse(args[++i]); break;
        case "--ws": wsPort = int.Parse(args[++i]); break;
        case "--size":
            var parts = args[++i].Split('x');
            (width, height) = (int.Parse(parts[0]), int.Parse(parts[1]));
            break;
    }
}

string pagePath = Path.Combine(FindRepoRoot(), "RemoteCanvas", "web", "index.html");
await using var recording = new RecordingTransport(recordPath);
var clients = new List<WebSocket>();
var clientsLock = new Lock();
int messages = 0;

var http = new HttpListener();
http.Prefixes.Add($"http://localhost:{httpPort}/");
http.Prefixes.Add($"http://localhost:{wsPort}/");
http.Start();
Console.WriteLine($"Page:      http://localhost:{httpPort}/?ws=localhost:{wsPort}");
Console.WriteLine($"WebSocket: ws://localhost:{wsPort}/  ({width}x{height})");
Console.WriteLine($"Recording: {Path.GetFullPath(recordPath)}");
Console.WriteLine("Keys: a/b click, A/B hold, q quit");

_ = Task.Run(async () =>
{
    while (http.IsListening)
    {
        HttpListenerContext ctx;
        try { ctx = await http.GetContextAsync(); }
        catch (HttpListenerException) { break; }
        catch (ObjectDisposedException) { break; }
        _ = Task.Run(() => Handle(ctx));
    }
});

// Without a console (started from a script) there are no keys: run until killed
if (Console.IsInputRedirected) await Task.Delay(Timeout.Infinite);

while (true)
{
    var key = Console.ReadKey(true).KeyChar;
    if (key == 'q') break;
    string? button = char.ToUpperInvariant(key) is 'A' or 'B' ? char.ToUpperInvariant(key).ToString() : null;
    if (button == null) continue;
    string action = char.IsUpper(key) ? "hold" : "click";
    await Broadcast($"{{\"event\":\"button\",\"button\":\"{button}\",\"action\":\"{action}\"}}");
    Console.WriteLine($"button {button} {action}");
}
http.Stop();
Console.WriteLine($"{messages} messages recorded");
return 0;

async Task Handle(HttpListenerContext ctx)
{
    if (ctx.Request.IsWebSocketRequest)
    {
        var ws = (await ctx.AcceptWebSocketAsync(null)).WebSocket;
        lock (clientsLock) clients.Add(ws);
        await Send(ws, $"{{\"event\":\"hello\",\"width\":{width},\"height\":{height},\"version\":1,\"maxMessage\":15360}}");
        Console.WriteLine("client connected");
        await ReceiveAll(ws);
        lock (clientsLock) clients.Remove(ws);
        Console.WriteLine("client disconnected");
        return;
    }

    // The page, read from disk on every request so edits show up on reload
    if (ctx.Request.Url?.AbsolutePath == "/" && ctx.Request.Url.Port == httpPort)
    {
        if (string.IsNullOrEmpty(ctx.Request.Url.Query))
        {
            ctx.Response.Redirect($"/?ws=localhost:{wsPort}");
        }
        else
        {
            byte[] page = await File.ReadAllBytesAsync(pagePath);
            ctx.Response.ContentType = "text/html; charset=utf-8";
            await ctx.Response.OutputStream.WriteAsync(page);
        }
    }
    else
    {
        ctx.Response.StatusCode = 404;
    }
    ctx.Response.Close();
}

async Task ReceiveAll(WebSocket ws)
{
    var buffer = new byte[64 * 1024];
    var message = new MemoryStream();
    while (ws.State == WebSocketState.Open)
    {
        WebSocketReceiveResult result;
        try { result = await ws.ReceiveAsync(buffer, CancellationToken.None); }
        catch (WebSocketException) { break; }
        if (result.MessageType == WebSocketMessageType.Close) break;

        message.Write(buffer, 0, result.Count);
        if (!result.EndOfMessage) continue;

        var data = message.ToArray();
        message.SetLength(0);
        Interlocked.Increment(ref messages);
        if (result.MessageType == WebSocketMessageType.Text)
            await recording.SendTextAsync(Encoding.UTF8.GetString(data));
        else
            await recording.SendBinaryAsync(data);
    }
}

async Task Broadcast(string json)
{
    WebSocket[] all;
    lock (clientsLock) all = [.. clients];
    foreach (var ws in all) await Send(ws, json);
}

static Task Send(WebSocket ws, string json) =>
    ws.SendAsync(Encoding.UTF8.GetBytes(json), WebSocketMessageType.Text, true, CancellationToken.None);

static string FindRepoRoot()
{
    for (var dir = new DirectoryInfo(AppContext.BaseDirectory); dir != null; dir = dir.Parent)
        if (File.Exists(Path.Combine(dir.FullName, "RemoteCanvas", "RemoteCanvas.ino"))) return dir.FullName;
    throw new DirectoryNotFoundException("run FakeDevice from inside the RemoteCanvas repository");
}
