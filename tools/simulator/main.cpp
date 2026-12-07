// PC simulator for RemoteCanvas.
//
// Compiles the real protocol and screens of the sketch (CanvasProtocol.cpp, StatusScreen.cpp) against
// fake M5Unified / Arduino headers, replays recorded WebSocket messages through them and saves what
// the screen shows, inside a drawn device body:
//   demo.gif     info screen, then a drawing session from the web page and a photo (recordings/web-session.txt)
//   dotnet.gif   the .NET demos (a recording made with RemoteCanvas.Demo --record)
//   screens.png  info screen on your WiFi, on its own access point, and "connecting"
//   core2.png    the same firmware on a 320x240 Core2: info screen and the .NET clock
//
// Usage: remotecanvas_sim <output folder> <web-session.txt> <showcase.txt> <clock-core2.txt>

#include "Arduino.h"
#include "M5Unified.h"
#include "CanvasProtocol.h"
#include "StatusScreen.h"

#include "GifWriter.h"
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

M5Canvas canvas(&M5.Display);
CanvasProtocol protocol(canvas);

// ---------------------------------------------------------------- device body

struct Body
{
	int padX, padTop, padBottom, bezel, radius;
	uint32_t color, edge, button;
	int buttonW, buttonH;   // 0: no button drawn
};

static const Body STICK = { 14, 20, 62, 5, 18, 0xFF6A13, 0xC4500C, 0x2A2A30, 46, 18 };
static const Body CORE2 = { 16, 16, 34, 6, 14, 0x303036, 0x1E1E22, 0x55555C, 0, 0 };

static constexpr uint32_t TRANSPARENT_KEY = 0x01000000;   // not a real RGB888 colour
static constexpr int SCALE = 2;

struct Image
{
	int w = 0, h = 0;
	std::vector<uint32_t> px;
};

static bool InRoundRect(int x, int y, int x0, int y0, int w, int h, int r)
{
	if (x < x0 || y < y0 || x >= x0 + w || y >= y0 + h) return false;
	int cx = x < x0 + r ? x0 + r : (x >= x0 + w - r ? x0 + w - r - 1 : x);
	int cy = y < y0 + r ? y0 + r : (y >= y0 + h - r ? y0 + h - r - 1 : y);
	return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

static uint32_t Rgb888(uint16_t c)
{
	uint32_t r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
	return (r << 16) | (g << 8) | b;
}

// The screen drawn inside a device-shaped body (no logos, just the shape)
static Image Compose(const Body& body)
{
	const int sw = M5.Display.width(), sh = M5.Display.height();
	Image img;
	img.w = sw + 2 * body.padX;
	img.h = sh + body.padTop + body.padBottom;
	img.px.assign(size_t(img.w) * img.h, TRANSPARENT_KEY);

	const int bx = (img.w - body.buttonW) / 2, by = body.padTop + sh + body.bezel + (body.padBottom - body.bezel - body.buttonH) / 2;
	for (int y = 0; y < img.h; y++)
		for (int x = 0; x < img.w; x++)
		{
			uint32_t c = TRANSPARENT_KEY;
			if (InRoundRect(x, y, 0, 0, img.w, img.h, body.radius)) c = body.edge;
			if (InRoundRect(x, y, 2, 2, img.w - 4, img.h - 4, body.radius - 2)) c = body.color;
			if (InRoundRect(x, y, body.padX - body.bezel, body.padTop - body.bezel, sw + 2 * body.bezel, sh + 2 * body.bezel, 4)) c = 0x0A0A0C;
			if (body.buttonW && InRoundRect(x, y, bx, by, body.buttonW, body.buttonH, 6)) c = body.button;
			img.px[size_t(y) * img.w + x] = c;
		}
	if (!body.buttonW)   // Core2: three touch button marks under the screen
		for (int i = 1; i <= 3; i++)
			for (int x = -10; x <= 10; x++)
				img.px[size_t(body.padTop + sh + body.padBottom / 2) * img.w + img.w * i / 4 + x] = body.button;

	for (int y = 0; y < sh; y++)
		for (int x = 0; x < sw; x++)
			img.px[size_t(y + body.padTop) * img.w + x + body.padX] = Rgb888(M5.Display.readPixel(x, y));
	return img;
}

static Image SideBySide(const std::vector<Image>& images, int gap)
{
	Image out;
	for (auto& i : images) { out.w += i.w + gap; out.h = std::max(out.h, i.h); }
	out.w -= gap;
	out.px.assign(size_t(out.w) * out.h, TRANSPARENT_KEY);
	int x0 = 0;
	for (auto& i : images)
	{
		for (int y = 0; y < i.h; y++)
			for (int x = 0; x < i.w; x++) out.px[size_t(y + (out.h - i.h) / 2) * out.w + x0 + x] = i.px[size_t(y) * i.w + x];
		x0 += i.w + gap;
	}
	return out;
}

// ---------------------------------------------------------------- GIF: fixed 6x7x6 colour cube + body colours

static std::vector<uint32_t> g_palette;
static int g_transparentIndex;

static void BuildPalette()
{
	for (int r = 0; r < 6; r++)
		for (int g = 0; g < 7; g++)
			for (int b = 0; b < 6; b++)
				g_palette.push_back(((r * 51) << 16) | ((g * 255 / 6) << 8) | (b * 51));
	for (uint32_t c : { STICK.color, STICK.edge, STICK.button }) g_palette.push_back(c);
	g_transparentIndex = (int)g_palette.size();
	g_palette.push_back(0);
}

static uint8_t Index(uint32_t c)
{
	if (c == TRANSPARENT_KEY) return (uint8_t)g_transparentIndex;
	for (int i = 252; i < g_transparentIndex; i++)
		if (g_palette[i] == c) return (uint8_t)i;
	int r = (((c >> 16) & 255) * 5 + 127) / 255, g = (((c >> 8) & 255) * 6 + 127) / 255, b = ((c & 255) * 5 + 127) / 255;
	return (uint8_t)(r * 42 + g * 6 + b);
}

// Collects frames with their simulated time; delays come from the time between frames
class Recorder
{
public:
	void add(const Image& img, double ms) { frames.push_back(img); times.push_back(ms); }
	void hold(double ms) { if (!times.empty()) extra[times.size() - 1] += ms; }

	void write(const std::string& path)
	{
		GifWriter gif;
		gif.Open(path.c_str(), frames[0].w, frames[0].h, SCALE, g_palette);
		gif.SetTransparent(g_transparentIndex);
		for (size_t i = 0; i < frames.size(); i++)
		{
			std::vector<uint8_t> idx(frames[i].px.size());
			for (size_t p = 0; p < idx.size(); p++) idx[p] = Index(frames[i].px[p]);
			double ms = (i + 1 < frames.size() ? times[i + 1] - times[i] : 0) + extra[i];
			gif.AddFrame(idx, std::max(2, (int)(ms / 10 + 0.5)));
		}
		gif.Close();
		printf("%s: %zu frames\n", path.c_str(), frames.size());
	}

private:
	std::vector<Image> frames;
	std::vector<double> times;
	std::map<size_t, double> extra;
};

// ---------------------------------------------------------------- PNG (stored deflate, no zlib needed)

static uint32_t Crc32(const uint8_t* data, size_t len, uint32_t crc = 0)
{
	crc = ~crc;
	for (size_t i = 0; i < len; i++)
	{
		crc ^= data[i];
		for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
	}
	return ~crc;
}

static void WritePng(const std::string& path, const Image& img)
{
	const int w = img.w * SCALE, h = img.h * SCALE;
	std::vector<uint8_t> raw;
	for (int y = 0; y < h; y++)
	{
		raw.push_back(0);
		for (int x = 0; x < w; x++)
		{
			uint32_t c = img.px[size_t(y / SCALE) * img.w + x / SCALE];
			bool clear = c == TRANSPARENT_KEY;
			raw.push_back(clear ? 0 : (c >> 16) & 255);
			raw.push_back(clear ? 0 : (c >> 8) & 255);
			raw.push_back(clear ? 0 : c & 255);
			raw.push_back(clear ? 0 : 255);
		}
	}
	std::vector<uint8_t> z = { 0x78, 0x01 };
	for (size_t pos = 0; pos < raw.size(); pos += 65535)
	{
		size_t n = std::min<size_t>(65535, raw.size() - pos);
		z.push_back(pos + n == raw.size() ? 1 : 0);
		z.push_back(uint8_t(n & 255)); z.push_back(uint8_t(n >> 8));
		z.push_back(uint8_t(~n & 255)); z.push_back(uint8_t((~n >> 8) & 255));
		z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
	}
	uint32_t a = 1, b = 0;
	for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
	uint32_t adler = (b << 16) | a;
	for (int s = 24; s >= 0; s -= 8) z.push_back(uint8_t(adler >> s));

	FILE* f = fopen(path.c_str(), "wb");
	if (!f) { printf("cannot write %s\n", path.c_str()); return; }
	auto chunk = [f](const char* type, const std::vector<uint8_t>& data)
	{
		uint8_t len[4] = { uint8_t(data.size() >> 24), uint8_t(data.size() >> 16), uint8_t(data.size() >> 8), uint8_t(data.size()) };
		fwrite(len, 1, 4, f);
		std::vector<uint8_t> body(type, type + 4);
		body.insert(body.end(), data.begin(), data.end());
		fwrite(body.data(), 1, body.size(), f);
		uint32_t crc = Crc32(body.data(), body.size());
		uint8_t c[4] = { uint8_t(crc >> 24), uint8_t(crc >> 16), uint8_t(crc >> 8), uint8_t(crc) };
		fwrite(c, 1, 4, f);
	};
	static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
	fwrite(sig, 1, 8, f);
	chunk("IHDR", { uint8_t(w >> 24), uint8_t(w >> 16), uint8_t(w >> 8), uint8_t(w), uint8_t(h >> 24), uint8_t(h >> 16), uint8_t(h >> 8), uint8_t(h), 8, 6, 0, 0, 0 });
	chunk("IDAT", z);
	chunk("IEND", {});
	fclose(f);
	printf("%s\n", path.c_str());
}

// ---------------------------------------------------------------- recordings

struct Message
{
	double ms;
	bool binary;
	std::string payload;
};

static std::vector<uint8_t> Base64(const std::string& s)
{
	static int8_t table[256];
	static bool ready = false;
	if (!ready)
	{
		std::fill(std::begin(table), std::end(table), -1);
		const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		for (int i = 0; i < 64; i++) table[(uint8_t)chars[i]] = (int8_t)i;
		ready = true;
	}
	std::vector<uint8_t> out;
	uint32_t acc = 0;
	int bits = 0;
	for (char c : s)
	{
		int v = table[(uint8_t)c];
		if (v < 0) continue;
		acc = (acc << 6) | v;
		bits += 6;
		if (bits >= 8) { bits -= 8; out.push_back(uint8_t(acc >> bits)); }
	}
	return out;
}

// "<ms> T <json>" or "<ms> B <base64>", as written by RecordingTransport
static std::vector<Message> Load(const std::string& path)
{
	std::vector<Message> messages;
	std::ifstream in(path, std::ios::binary);
	if (!in) { printf("cannot read %s\n", path.c_str()); exit(1); }
	std::string line;
	while (std::getline(in, line))
	{
		size_t a = line.find(' '), b = line.find(' ', a + 1);
		if (a == std::string::npos || b == std::string::npos) continue;
		messages.push_back({ std::stod(line.substr(0, a)), line[a + 1] == 'B', line.substr(b + 1) });
	}
	return messages;
}

// Runs messages through the real protocol code and records a frame on every push.
// Pauses longer than maxGapMs (a person picking the next colour...) are shortened.
static void Replay(const std::vector<Message>& messages, Recorder& rec, const Body& body, double& clock,
                   double maxGapMs = 1e9, double fromMs = -1, double toMs = 1e18)
{
	double last = -1;
	for (const Message& m : messages)
	{
		if (m.ms < fromMs || m.ms > toMs) continue;
		if (last >= 0) clock += std::min(m.ms - last, maxGapMs);
		last = m.ms;

		ProtocolResult r;
		if (m.binary)
		{
			std::vector<uint8_t> data = Base64(m.payload);
			r = protocol.handleBinary(data.data(), data.size());
		}
		else
		{
			std::string json = m.payload;   // parsed in place, as on the device
			r = protocol.handleText(json.data(), json.size());
		}
		if (r.error[0]) printf("  device error: %s\n", r.error);
		if (r.push)
		{
			canvas.pushSprite(0, 0);
			rec.add(Compose(body), clock);
		}
	}
}

static void Setup(int panelW, int panelH, int rotation, m5::board_t board)
{
	M5.board = board;
	M5.Display.panelW = panelW;
	M5.Display.panelH = panelH;
	M5.Display.setRotation(rotation);
	canvas.createSprite(M5.Display.width(), M5.Display.height());
	canvas.fillScreen(TFT_BLACK);
}

static NetworkInfo HomeWifi(int clients)
{
	NetworkInfo info;
	info.ssid = "MyHomeWiFi";
	info.ip = "192.168.1.57";
	info.hostname = "remotecanvas";
	info.clients = clients;
	return info;
}

int main(int argc, char** argv)
{
	if (argc < 5)
	{
		printf("usage: remotecanvas_sim <output folder> <web-session.txt> <showcase.txt> <clock-core2.txt>\n");
		return 1;
	}
	const std::string out = argv[1];
	BuildPalette();

	// demo.gif: scan the QR, a phone connects, someone draws "Hi" and a heart, then sends a photo
	{
		Setup(135, 240, 0, m5::board_t::board_M5StickCPlus);
		Recorder rec;
		double clock = 0;
		StatusScreen::drawInfo(HomeWifi(0));
		rec.add(Compose(STICK), clock);
		rec.hold(1800);
		StatusScreen::drawInfo(HomeWifi(1));
		rec.add(Compose(STICK), clock);
		rec.hold(700);

		auto session = Load(argv[2]);
		double photoAt = 1e18;   // the photo is the first binary message
		for (auto& m : session) if (m.binary) { photoAt = m.ms; break; }
		Replay(session, rec, STICK, clock, 90, -1, photoAt - 1);
		rec.hold(1200);
		Replay(session, rec, STICK, clock, 90, photoAt);
		rec.hold(2200);
		rec.write(out + "/demo.gif");
	}

	// dotnet.gif: shapes, bouncing balls, clock and plasma sent from C#
	{
		Setup(135, 240, 0, m5::board_t::board_M5StickCPlus);
		Recorder rec;
		double clock = 0;
		Replay(Load(argv[3]), rec, STICK, clock, 300);
		rec.write(out + "/dotnet.gif");
	}

	// screens.png: the screens the device draws by itself
	{
		Setup(135, 240, 0, m5::board_t::board_M5StickCPlus);
		std::vector<Image> shots;
		StatusScreen::drawInfo(HomeWifi(1));
		shots.push_back(Compose(STICK));

		NetworkInfo ap;
		ap.accessPoint = true;
		ap.ssid = "RemoteCanvas-3F2A";
		ap.password = "remotecanvas";
		ap.ip = "192.168.4.1";
		ap.hostname = "remotecanvas";
		StatusScreen::drawInfo(ap);
		shots.push_back(Compose(STICK));

		StatusScreen::drawConnecting("MyHomeWiFi", 2);
		shots.push_back(Compose(STICK));
		WritePng(out + "/screens.png", SideBySide(shots, 24));
	}

	// core2.png: same firmware in landscape on a 320x240 Core2
	{
		Setup(240, 320, 1, m5::board_t::board_M5StackCore2);   // native panel is portrait, rotation 1 = landscape
		std::vector<Image> shots;
		StatusScreen::drawInfo(HomeWifi(1));
		shots.push_back(Compose(CORE2));

		Recorder rec;
		double clock = 0;
		Replay(Load(argv[4]), rec, CORE2, clock);
		shots.push_back(Compose(CORE2));
		WritePng(out + "/core2.png", SideBySide(shots, 24));
	}
	return 0;
}
