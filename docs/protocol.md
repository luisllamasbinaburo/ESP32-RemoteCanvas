# RemoteCanvas protocol (version 1)

The device runs a WebSocket server on port **81** (`ws://remotecanvas.local:81/`). Any language with a
WebSocket client can draw on it. The drawing page on port 80 and the .NET client in `pc/` use exactly this.

Everything is drawn on an off-screen canvas the size of the screen. **Nothing shows until a `push`**, so a
whole frame appears at once, without flicker.

## Device → client

Text messages with JSON.

| Event | When | Example |
|---|---|---|
| `hello` | right after connecting, and as the answer to `info` | `{"event":"hello","width":135,"height":240,"version":1,"maxMessage":15360}` |
| `button` | a button is clicked or held (to every client) | `{"event":"button","button":"A","action":"click"}` |
| `error` | a message could not be used (only to its sender) | `{"event":"error","message":"unknown cmd 'cirle'"}` |

- `width`, `height`: canvas size in pixels. 135x240 on the M5StickC Plus (portrait), 320x240 on the Core2.
- `maxMessage`: largest WebSocket message the device accepts, in bytes.
- `button`: `A` or `B`. `action`: `click` (short press) or `hold` (1 s). Holding B also shows or hides the
  info screen on the device.

## Client → device: JSON commands

One command per message, or several in a JSON array (recommended: one array per frame, ending in `push`):

```json
[
  {"cmd":"clear"},
  {"cmd":"circle","x":67,"y":120,"r":30,"color":"#ff9a1f","fill":true},
  {"cmd":"text","x":67,"y":170,"text":"Hello","color":"#ffffff","size":2,"align":"center"},
  {"cmd":"push"}
]
```

| `cmd` | Fields | Notes |
|---|---|---|
| `clear` | `color` | Fills the canvas. Default black. |
| `pixel` | `x`, `y`, `color` | |
| `line` | `x0`, `y0`, `x1`, `y1`, `color`, `width` | `width` > 1: anti-aliased, round ends. |
| `rect` | `x`, `y`, `w`, `h`, `color`, `fill`, `radius` | `radius` > 0: rounded corners. |
| `circle` | `x`, `y`, `r`, `color`, `fill` | |
| `triangle` | `x0`, `y0`, `x1`, `y1`, `x2`, `y2`, `color`, `fill` | |
| `text` | `x`, `y`, `text`, `color`, `size`, `align` | Built-in 6x8 font, `size` 1..8. `y` is the top. `align`: `left` (default), `center`, `right`: where `x` is. |
| `push` | | Shows the canvas on the screen. |
| `brightness` | `value` | 0..255, right away. |
| `info` | | The device answers with `hello`. |

- Colours: `"#rrggbb"`, `"#rgb"` or an RGB565 number (`63488` is red). Shapes default to white.
  The screen is RGB565, so `#ff9a1f` shows as the nearest of its 65,536 colours.
- Coordinates may be decimals; they are rounded. They are clamped to ±4096.
- `fill` defaults to `false`.
- Keep each JSON message under ~8 KB: the device parses it in RAM. The .NET client and the page split
  long batches for you.

## Client → device: images (binary)

For photos, video or anything computed pixel by pixel, send a binary message:

| Bytes | Field |
|---|---|
| 0 | `1` (image block) |
| 1 | flags: bit 0 = `push` after drawing |
| 2-3 | x (uint16, little endian) |
| 4-5 | y |
| 6-7 | width |
| 8-9 | height |
| 10... | width × height pixels, RGB565, little endian, row by row |

A full 135x240 frame is 64,800 bytes, more than `maxMessage`, so send it as horizontal strips
(56 rows each on the StickC Plus) and set the push flag only on the last one.

RGB565 from 8-bit RGB: `((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)`.

## Minimal clients

Python (`pip install websockets`):

```python
import asyncio, json, websockets

async def main():
    async with websockets.connect("ws://remotecanvas.local:81/") as ws:
        hello = json.loads(await ws.recv())
        w, h = hello["width"], hello["height"]
        await ws.send(json.dumps([
            {"cmd": "clear"},
            {"cmd": "circle", "x": w // 2, "y": h // 2, "r": 40, "color": "#ff9a1f", "fill": True},
            {"cmd": "push"},
        ]))

asyncio.run(main())
```

Browser console, on the drawing page itself (browsers block `ws://` from `https://` pages):

```js
const ws = new WebSocket("ws://remotecanvas.local:81/");
ws.onopen = () => ws.send(JSON.stringify([{cmd: "clear", color: "#0a84ff"}, {cmd: "push"}]));
```
