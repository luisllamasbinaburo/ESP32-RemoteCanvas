// Copyright (c) 2020-2026 Luis Llamas (www.luisllamas.es)
// Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.

// Demos for RemoteCanvas.
//
//   dotnet run -- <demo> [host] [--seconds N] [--record file.txt] [--size WxH]
//
//   demos:  shapes | bounce | clock | plasma | counter | showcase (the first four in a row)
//   host:   the device, default remotecanvas.local (host:port for another port)
//   --record writes the messages to a file instead of sending them (tools/simulator replays it)

using RemoteCanvas;
using RemoteCanvas.Demo;

var demos = new Dictionary<string, Func<RemoteCanvasClient, CancellationToken, Task>>
{
    ["shapes"] = Demos.Shapes,
    ["bounce"] = Demos.Bounce,
    ["clock"] = Demos.Clock,
    ["plasma"] = Demos.Plasma,
    ["counter"] = Demos.Counter,
};

string? demoName = null, host = null, recordPath = null;
double seconds = 0;
int width = 135, height = 240;
for (int i = 0; i < args.Length; i++)
{
    switch (args[i])
    {
        case "--seconds": seconds = double.Parse(args[++i], System.Globalization.CultureInfo.InvariantCulture); break;
        case "--record": recordPath = args[++i]; break;
        case "--size":
            var parts = args[++i].Split('x');
            (width, height) = (int.Parse(parts[0]), int.Parse(parts[1]));
            break;
        default:
            if (demoName == null) demoName = args[i]; else host = args[i];
            break;
    }
}

if (demoName == null || (demoName != "showcase" && !demos.ContainsKey(demoName)))
{
    Console.WriteLine("usage: RemoteCanvas.Demo <shapes|bounce|clock|plasma|counter|showcase> [host] [--seconds N] [--record file] [--size WxH]");
    return 1;
}

await using var canvas = recordPath != null
    ? RemoteCanvasClient.Record(recordPath, width, height)
    : await Connect(host ?? "remotecanvas.local");

// "host" or "host:port"
static Task<RemoteCanvasClient> Connect(string address)
{
    int colon = address.LastIndexOf(':');
    return colon > 0
        ? RemoteCanvasClient.ConnectAsync(address[..colon], int.Parse(address[(colon + 1)..]))
        : RemoteCanvasClient.ConnectAsync(address);
}

Console.WriteLine(recordPath != null ? $"Recording to {recordPath} ({width}x{height})"
                                     : $"Connected: {canvas.Width}x{canvas.Height}. Ctrl+C to stop.");
canvas.Button += e => Console.WriteLine($"button {e.Button} {e.Action}");
canvas.DeviceError += message => Console.WriteLine($"device error: {message}");

using var stop = new CancellationTokenSource();
Console.CancelKeyPress += (_, e) => { e.Cancel = true; stop.Cancel(); };

// Run one demo for a while (forever by default, 8 s when recording)
async Task Run(Func<RemoteCanvasClient, CancellationToken, Task> demo, double duration)
{
    using var time = CancellationTokenSource.CreateLinkedTokenSource(stop.Token);
    if (duration > 0) time.CancelAfter(TimeSpan.FromSeconds(duration));
    try { await demo(canvas, time.Token); }
    catch (OperationCanceledException) { }
}

if (demoName == "showcase")
{
    foreach (var name in new[] { "shapes", "bounce", "clock", "plasma" })
    {
        if (stop.IsCancellationRequested) break;
        await Run(demos[name], seconds > 0 ? seconds : 6);
    }
}
else
{
    await Run(demos[demoName], seconds > 0 ? seconds : (recordPath != null ? 8 : 0));
}
return 0;
