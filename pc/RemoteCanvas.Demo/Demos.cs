// Copyright (c) 2020-2026 Luis Llamas (www.luisllamas.es)
// Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.

using RemoteCanvas;

namespace RemoteCanvas.Demo;

/// <summary>Each demo draws until the token is cancelled. They adapt to any canvas size.</summary>
static class Demos
{
    /// <summary>Random shapes piling up, a new one every 120 ms.</summary>
    public static async Task Shapes(RemoteCanvasClient c, CancellationToken ct)
    {
        var rnd = new Random(7);
        using var timer = new PeriodicTimer(TimeSpan.FromMilliseconds(120));
        for (int n = 0; ; n++)
        {
            if (n % 45 == 0)
            {
                c.Clear();
                Title(c, "Hello from .NET");
            }

            var color = Color.FromHsv(rnd.Next(360), 0.8);
            double x = rnd.Next(c.Width), y = 24 + rnd.Next(c.Height - 24), s = 6 + rnd.Next(Math.Min(c.Width, c.Height) / 5);
            bool fill = rnd.Next(2) == 0;
            switch (rnd.Next(4))
            {
                case 0: c.Circle(x, y, s / 2, color, fill); break;
                case 1: c.Rect(x - s / 2, y - s / 2, s, s, color, fill, radius: rnd.Next(2) * 4); break;
                case 2: c.Triangle(x, y - s / 2, x - s / 2, y + s / 2, x + s / 2, y + s / 2, color, fill); break;
                default: c.Line(x - s, y, x + s, y + rnd.Next(-20, 20), color, width: 1 + rnd.Next(5)); break;
            }
            Title(c, "Hello from .NET");   // shapes may land on the title: draw it again on top
            await c.PushAsync(ct);
            await timer.WaitForNextTickAsync(ct);
        }
    }

    /// <summary>Bouncing balls with gravity. Button A adds a ball, B kicks them all.</summary>
    public static async Task Bounce(RemoteCanvasClient c, CancellationToken ct)
    {
        var rnd = new Random(3);
        var balls = new List<Ball>();
        void AddBall() => balls.Add(new Ball(
            rnd.Next(10, c.Width - 10), rnd.Next(30, c.Height / 2),
            rnd.NextDouble() * 160 - 80, 0, 5 + rnd.Next(8), Color.FromHsv(rnd.Next(360), 0.85)));
        for (int i = 0; i < 6; i++) AddBall();

        bool add = false, kick = false;
        c.Button += e =>
        {
            if (e.Action != "click") return;
            if (e.Button == "A") add = true; else kick = true;
        };

        const double dt = 1 / 30.0, gravity = 400;
        using var timer = new PeriodicTimer(TimeSpan.FromSeconds(dt));
        while (true)
        {
            if (add) { add = false; AddBall(); }
            if (kick) { kick = false; foreach (var b in balls) b.Vy = -250 - rnd.Next(150); }

            c.Clear(new Color(12, 14, 22));
            foreach (var b in balls)
            {
                b.Vy += gravity * dt;
                b.X += b.Vx * dt;
                b.Y += b.Vy * dt;
                if (b.X < b.R) { b.X = b.R; b.Vx = -b.Vx; }
                if (b.X > c.Width - b.R) { b.X = c.Width - b.R; b.Vx = -b.Vx; }
                if (b.Y > c.Height - b.R) { b.Y = c.Height - b.R; b.Vy = -b.Vy * 0.9; }

                c.Circle(b.X, b.Y, b.R, b.Color, fill: true);
                c.Circle(b.X - b.R / 3, b.Y - b.R / 3, Math.Max(1, b.R / 4), Color.White, fill: true);   // shine
            }
            c.Text(4, 4, $"{balls.Count} balls  A:+1 B:kick", Color.Grey);
            await c.PushAsync(ct);
            await timer.WaitForNextTickAsync(ct);
        }
    }

    sealed class Ball(double x, double y, double vx, double vy, double r, Color color)
    {
        public double X = x, Y = y, Vx = vx, Vy = vy;
        public readonly double R = r;
        public readonly Color Color = color;
    }

    /// <summary>An analog clock with the PC's time, 10 frames per second for a smooth second hand.</summary>
    public static async Task Clock(RemoteCanvasClient c, CancellationToken ct)
    {
        using var timer = new PeriodicTimer(TimeSpan.FromMilliseconds(100));
        while (true)
        {
            var now = DateTime.Now;
            // The dial and two lines of text under it, centred on any screen
            const double textHeight = 52;
            double r = Math.Min(c.Width, c.Height - textHeight) / 2.0 - 6;
            double cx = c.Width / 2.0, cy = Math.Max(6, (c.Height - 2 * r - textHeight) / 2) + r;

            c.Clear();
            c.Circle(cx, cy, r, new Color(30, 34, 44), fill: true);
            c.Circle(cx, cy, r, Color.Orange);
            for (int i = 0; i < 60; i++)
            {
                double a = i * Math.PI / 30, inner = i % 5 == 0 ? r - 9 : r - 4;
                c.Line(cx + Math.Sin(a) * inner, cy - Math.Cos(a) * inner, cx + Math.Sin(a) * (r - 2), cy - Math.Cos(a) * (r - 2),
                       i % 5 == 0 ? Color.White : Color.Grey, width: i % 5 == 0 ? 2 : 1);
            }

            double sec = now.Second + now.Millisecond / 1000.0, min = now.Minute + sec / 60, hour = now.Hour % 12 + min / 60;
            Hand(c, cx, cy, hour * Math.PI / 6, r * 0.5, 5, Color.White);
            Hand(c, cx, cy, min * Math.PI / 30, r * 0.75, 3, Color.White);
            Hand(c, cx, cy, sec * Math.PI / 30, r * 0.85, 1.5, Color.Red);
            c.Circle(cx, cy, 4, Color.Red, fill: true);

            double textY = cy + r + 14;
            c.Text(cx, textY, now.ToString("HH:mm:ss", System.Globalization.CultureInfo.InvariantCulture), Color.White, size: 2, TextAlign.Center);
            c.Text(cx, textY + 22, now.ToString("ddd d MMM", System.Globalization.CultureInfo.InvariantCulture).ToUpperInvariant(), Color.Grey, align: TextAlign.Center);
            await c.PushAsync(ct);
            await timer.WaitForNextTickAsync(ct);
        }
    }

    static void Hand(RemoteCanvasClient c, double cx, double cy, double angle, double length, double width, Color color) =>
        c.Line(cx, cy, cx + Math.Sin(angle) * length, cy - Math.Cos(angle) * length, color, width);

    /// <summary>
    /// The classic plasma effect computed on the PC and streamed as full RGB565 frames (binary messages),
    /// with the frame rate drawn on top using normal commands.
    /// </summary>
    public static async Task Plasma(RemoteCanvasClient c, CancellationToken ct)
    {
        int w = c.Width, h = c.Height;
        var pixels = new ushort[w * h];
        var palette = new ushort[256];
        for (int i = 0; i < 256; i++) palette[i] = Color.FromHsv(i * 360.0 / 256, 0.9, 1).ToRgb565();

        // At most 15 frames per second: a full frame is ~64 KB and the WiFi sets the real limit
        using var timer = new PeriodicTimer(TimeSpan.FromMilliseconds(66));
        var clock = System.Diagnostics.Stopwatch.StartNew();
        double fps = 0, lastFrame = 0;
        while (true)
        {
            double t = clock.Elapsed.TotalSeconds;
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    double v = Math.Sin(x * 0.06 + t) + Math.Sin(y * 0.05 - t * 1.3)
                             + Math.Sin((x + y) * 0.04 + t * 0.7) + Math.Sin(Math.Sqrt(x * x + y * y) * 0.06 - t * 2);
                    pixels[y * w + x] = palette[(int)((v + 4) * 32) & 255];
                }

            await c.DrawImageAsync(0, 0, w, h, pixels, push: false, ct);
            c.Rect(2, 2, 58, 12, Color.Black, fill: true, radius: 3);
            c.Text(6, 4, fps.ToString("0.0 fps", System.Globalization.CultureInfo.InvariantCulture), Color.White);
            await c.PushAsync(ct);

            double now = clock.Elapsed.TotalSeconds;
            fps = fps == 0 ? 1 / (now - lastFrame) : fps * 0.9 + 0.1 / (now - lastFrame);
            lastFrame = now;
            await timer.WaitForNextTickAsync(ct);
        }
    }

    /// <summary>A tally counter driven by the device's buttons: A counts, holding A resets.</summary>
    public static async Task Counter(RemoteCanvasClient c, CancellationToken ct)
    {
        int count = 0;
        var changed = new SemaphoreSlim(1);   // starts signalled: draw once at the beginning
        c.Button += e =>
        {
            if (e.Button != "A") return;
            count = e.Action == "hold" ? 0 : count + 1;
            changed.Release();
        };

        while (true)
        {
            await changed.WaitAsync(ct);
            c.Clear();
            Title(c, "Press A");
            c.Text(c.Width / 2.0, c.Height / 2.0 - 20, count.ToString(), Color.FromHsv(count * 37 % 360, 0.8), size: 5, TextAlign.Center);
            c.Text(c.Width / 2.0, c.Height - 20, "hold A: reset", Color.Grey, align: TextAlign.Center);
            await c.PushAsync(ct);
        }
    }

    static void Title(RemoteCanvasClient c, string text)
    {
        c.Rect(0, 0, c.Width, 18, Color.Orange, fill: true);
        c.Text(c.Width / 2.0, 5, text, Color.Black, align: TextAlign.Center);
    }
}
