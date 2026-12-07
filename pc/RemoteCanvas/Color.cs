// Copyright (c) 2020-2026 Luis Llamas (www.luisllamas.es)
// Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.

namespace RemoteCanvas;

/// <summary>A 24-bit colour. The device stores RGB565, so the low bits of each channel are dropped.</summary>
public readonly record struct Color(byte R, byte G, byte B)
{
    public static readonly Color Black = new(0, 0, 0);
    public static readonly Color White = new(255, 255, 255);
    public static readonly Color Red = new(255, 59, 48);
    public static readonly Color Orange = new(255, 154, 31);
    public static readonly Color Yellow = new(255, 214, 10);
    public static readonly Color Green = new(52, 199, 89);
    public static readonly Color Cyan = new(0, 199, 190);
    public static readonly Color Blue = new(10, 132, 255);
    public static readonly Color Purple = new(191, 90, 242);
    public static readonly Color Grey = new(140, 143, 152);

    /// <summary>The 16-bit value the device uses: 5 bits red, 6 green, 5 blue.</summary>
    public ushort ToRgb565() => (ushort)(((R & 0xF8) << 8) | ((G & 0xFC) << 3) | (B >> 3));

    /// <summary>"#rrggbb", as the protocol expects it.</summary>
    public string ToHex() => $"#{R:x2}{G:x2}{B:x2}";

    /// <summary>Hue in degrees, saturation and value from 0 to 1.</summary>
    public static Color FromHsv(double hue, double saturation = 1, double value = 1)
    {
        hue = ((hue % 360) + 360) % 360;
        double c = value * saturation, x = c * (1 - Math.Abs(hue / 60 % 2 - 1)), m = value - c;
        (double r, double g, double b) = (int)(hue / 60) switch
        {
            0 => (c, x, 0.0), 1 => (x, c, 0.0), 2 => (0.0, c, x),
            3 => (0.0, x, c), 4 => (x, 0.0, c), _ => (c, 0.0, x),
        };
        return new Color((byte)Math.Round((r + m) * 255), (byte)Math.Round((g + m) * 255), (byte)Math.Round((b + m) * 255));
    }

    public override string ToString() => ToHex();
}
