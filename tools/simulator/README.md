# RemoteCanvas simulator

Generates the images in `docs/images` with the real firmware code, no device needed.

It compiles `CanvasProtocol.cpp` and `StatusScreen.cpp` from the sketch against small fake
`Arduino.h` / `M5Unified.h` headers (an RGB565 framebuffer in RAM), replays recorded WebSocket
messages through them and saves the screen inside a drawn device body.

## Build and run

Needs CMake, a C++17 compiler, the .NET 10 SDK and the Arduino libraries ArduinoJson and M5Unified
(with M5GFX: the simulator uses its QR encoder). ImageMagick is optional, to shrink the files.

```bash
bash tools/simulator/make_images.sh
```

If your Arduino libraries are not in `~/Documents/Arduino/libraries` (Windows) or `~/Arduino/libraries`,
configure once with `cmake -S tools/simulator -B tools/simulator/build -DARDUINO_LIBRARIES=<folder>`.

## What it generates

| File | Source |
|---|---|
| `demo.gif` | info screen, then `recordings/web-session.txt`: a session on the drawing page and a photo |
| `dotnet.gif` | the .NET `showcase` demo, recorded with `--record` |
| `screens.png` | info screen (home WiFi and access point) and "connecting" |
| `core2.png` | info screen and the .NET clock on a 320x240 Core2 |

## Recordings

Each line is one WebSocket message: `<milliseconds> T <json>` or `<milliseconds> B <base64>`.

- `RemoteCanvas.Demo <demo> --record file.txt` writes one without a device.
- `tools/FakeDevice` serves the drawing page on `http://localhost:8080/` and records everything the page
  sends. That is how `web-session.txt` was made.
