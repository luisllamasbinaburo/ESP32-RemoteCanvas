#!/usr/bin/env bash
# Regenerates docs/images. Needs CMake, a C++17 compiler, the .NET 10 SDK (to record the .NET demos)
# and, optionally, ImageMagick (`magick`) to shrink the GIFs.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SIM="$ROOT/tools/simulator"
OUT="$ROOT/docs/images"
REC="$SIM/build/recordings"

cmake -S "$SIM" -B "$SIM/build" > /dev/null
cmake --build "$SIM/build" --config Release > /dev/null

# Record the .NET demos to files instead of sending them to a device
mkdir -p "$REC" "$OUT"
DEMO=(dotnet run --project "$ROOT/pc/RemoteCanvas.Demo" -c Release --)
"${DEMO[@]}" showcase --seconds 3 --record "$REC/showcase.txt"
"${DEMO[@]}" clock --seconds 0.5 --size 320x240 --record "$REC/clock-core2.txt"

EXE="$SIM/build/remotecanvas_sim"
[ -f "$SIM/build/Release/remotecanvas_sim.exe" ] && EXE="$SIM/build/Release/remotecanvas_sim.exe"
"$EXE" "$OUT" "$SIM/recordings/web-session.txt" "$REC/showcase.txt" "$REC/clock-core2.txt"

# Store only the pixels that change between frames, and compress the PNGs (written uncompressed)
if command -v magick > /dev/null; then
  for gif in "$OUT"/*.gif; do magick "$gif" -layers Optimize "$gif"; done
  for png in "$OUT"/*.png; do magick "$png" -define png:compression-level=9 "$png"; done
fi
ls -la "$OUT"
