// Just enough of M5Unified / M5GFX to run CanvasProtocol and StatusScreen on a PC.
// The display is an RGB565 framebuffer; its panel size is chosen by the simulator
// (135x240 for the M5StickC Plus, 320x240 for the Core2).
#pragma once

#include "Arduino.h"
#include "glcdfont.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "utility/lgfx_qrcode.h"   // the QR encoder of M5GFX itself, so the codes are identical

enum class textdatum_t : uint8_t
{
	top_left = 0, top_center = 1, top_right = 2,
	middle_left = 4, middle_center = 5, middle_right = 6,
	bottom_left = 8, bottom_center = 9, bottom_right = 10,
};

namespace lgfx { struct rgb565_t { uint16_t raw; }; }

namespace m5
{
	enum class board_t { board_unknown, board_M5StickC, board_M5StickCPlus, board_M5StickCPlus2, board_M5StackCore2 };
}

static constexpr uint16_t TFT_BLACK = 0x0000, TFT_WHITE = 0xFFFF;

class SimGfx
{
public:
	std::vector<uint16_t> px;

	int32_t width() const { return _w; }
	int32_t height() const { return _h; }

	void drawPixel(int32_t x, int32_t y, uint16_t c)
	{
		if (x >= 0 && y >= 0 && x < _w && y < _h) px[size_t(y) * _w + x] = c;
	}
	uint16_t readPixel(int32_t x, int32_t y) const { return (x >= 0 && y >= 0 && x < _w && y < _h) ? px[size_t(y) * _w + x] : 0; }

	void fillScreen(uint16_t c) { std::fill(px.begin(), px.end(), c); }
	void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
	{
		int32_t x0 = std::max(x, 0), y0 = std::max(y, 0), x1 = std::min(x + w, _w), y1 = std::min(y + h, _h);
		for (int32_t j = y0; j < y1; j++)
			for (int32_t i = x0; i < x1; i++) px[size_t(j) * _w + i] = c;
	}
	void drawFastHLine(int32_t x, int32_t y, int32_t w, uint16_t c) { fillRect(x, y, w, 1, c); }
	void drawFastVLine(int32_t x, int32_t y, int32_t h, uint16_t c) { fillRect(x, y, 1, h, c); }
	void drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
	{
		drawFastHLine(x, y, w, c); drawFastHLine(x, y + h - 1, w, c);
		drawFastVLine(x, y, h, c); drawFastVLine(x + w - 1, y, h, c);
	}

	void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
	{
		int32_t dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
		int32_t dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
		int32_t err = dx + dy;
		for (int guard = 0; guard < 20000; guard++)
		{
			drawPixel(x0, y0, c);
			if (x0 == x1 && y0 == y1) break;
			int32_t e2 = 2 * err;
			if (e2 >= dy) { err += dy; x0 += sx; }
			if (e2 <= dx) { err += dx; y0 += sy; }
		}
	}

	// The device draws this anti-aliased; here it is a solid capsule of radius r, close enough
	void drawWideLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, float r, uint16_t c)
	{
		int32_t minX = std::min(x0, x1) - (int32_t)r - 1, maxX = std::max(x0, x1) + (int32_t)r + 1;
		int32_t minY = std::min(y0, y1) - (int32_t)r - 1, maxY = std::max(y0, y1) + (int32_t)r + 1;
		float dx = float(x1 - x0), dy = float(y1 - y0), len2 = dx * dx + dy * dy;
		for (int32_t y = std::max(minY, 0); y <= std::min(maxY, _h - 1); y++)
			for (int32_t x = std::max(minX, 0); x <= std::min(maxX, _w - 1); x++)
			{
				float t = len2 > 0 ? std::clamp(((x - x0) * dx + (y - y0) * dy) / len2, 0.0f, 1.0f) : 0.0f;
				float ex = x - (x0 + t * dx), ey = y - (y0 + t * dy);
				if (ex * ex + ey * ey <= r * r) px[size_t(y) * _w + x] = c;
			}
	}

	// Circles: same midpoint algorithm as Adafruit GFX / M5GFX. quadrants: 1 top-left, 2 top-right, 4 bottom-right, 8 bottom-left
	void drawCircle(int32_t x0, int32_t y0, int32_t r, uint16_t c, uint8_t quadrants = 15)
	{
		int32_t f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
		auto plot8 = [&](int32_t a, int32_t b)
		{
			if (quadrants & 4) { drawPixel(x0 + a, y0 + b, c); drawPixel(x0 + b, y0 + a, c); }
			if (quadrants & 8) { drawPixel(x0 - a, y0 + b, c); drawPixel(x0 - b, y0 + a, c); }
			if (quadrants & 2) { drawPixel(x0 + a, y0 - b, c); drawPixel(x0 + b, y0 - a, c); }
			if (quadrants & 1) { drawPixel(x0 - a, y0 - b, c); drawPixel(x0 - b, y0 - a, c); }
		};
		plot8(0, r);
		while (x < y)
		{
			if (f >= 0) { y--; ddy += 2; f += ddy; }
			x++; ddx += 2; f += ddx;
			plot8(x, y);
		}
	}
	void fillCircle(int32_t x0, int32_t y0, int32_t r, uint16_t c)
	{
		drawFastVLine(x0, y0 - r, 2 * r + 1, c);
		int32_t f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
		while (x < y)
		{
			if (f >= 0) { y--; ddy += 2; f += ddy; }
			x++; ddx += 2; f += ddx;
			drawFastVLine(x0 + x, y0 - y, 2 * y + 1, c); drawFastVLine(x0 - x, y0 - y, 2 * y + 1, c);
			drawFastVLine(x0 + y, y0 - x, 2 * x + 1, c); drawFastVLine(x0 - y, y0 - x, 2 * x + 1, c);
		}
	}

	void drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
	{
		r = std::min(r, std::min(w, h) / 2);
		drawFastHLine(x + r, y, w - 2 * r, c); drawFastHLine(x + r, y + h - 1, w - 2 * r, c);
		drawFastVLine(x, y + r, h - 2 * r, c); drawFastVLine(x + w - 1, y + r, h - 2 * r, c);
		drawCircle(x + r, y + r, r, c, 1); drawCircle(x + w - r - 1, y + r, r, c, 2);
		drawCircle(x + w - r - 1, y + h - r - 1, r, c, 4); drawCircle(x + r, y + h - r - 1, r, c, 8);
	}
	void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
	{
		r = std::min(r, std::min(w, h) / 2);
		fillRect(x + r, y, w - 2 * r, h, c);
		fillRect(x, y + r, w, h - 2 * r, c);
		fillCircle(x + r, y + r, r, c); fillCircle(x + w - r - 1, y + r, r, c);
		fillCircle(x + r, y + h - r - 1, r, c); fillCircle(x + w - r - 1, y + h - r - 1, r, c);
	}

	void drawTriangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint16_t c)
	{
		drawLine(x0, y0, x1, y1, c); drawLine(x1, y1, x2, y2, c); drawLine(x2, y2, x0, y0, c);
	}
	void fillTriangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint16_t c)
	{
		auto edge = [](int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t px, int32_t py)
		{ return (int64_t)(bx - ax) * (py - ay) - (int64_t)(by - ay) * (px - ax); };
		int64_t area = edge(x0, y0, x1, y1, x2, y2);
		if (area == 0) { drawLine(x0, y0, x1, y1, c); drawLine(x1, y1, x2, y2, c); return; }
		for (int32_t y = std::max(std::min({ y0, y1, y2 }), 0); y <= std::min(std::max({ y0, y1, y2 }), _h - 1); y++)
			for (int32_t x = std::max(std::min({ x0, x1, x2 }), 0); x <= std::min(std::max({ x0, x1, x2 }), _w - 1); x++)
			{
				int64_t a = edge(x1, y1, x2, y2, x, y), b = edge(x2, y2, x0, y0, x, y), d = edge(x0, y0, x1, y1, x, y);
				if (area > 0 ? (a >= 0 && b >= 0 && d >= 0) : (a <= 0 && b <= 0 && d <= 0)) px[size_t(y) * _w + x] = c;
			}
	}

	void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const lgfx::rgb565_t* data)
	{
		for (int32_t j = 0; j < h; j++)
			for (int32_t i = 0; i < w; i++) drawPixel(x + i, y + j, data[j * w + i].raw);
	}

	// Same layout as LGFXBase::qrcode: white quiet zone, black modules
	void qrcode(const char* text, int32_t x, int32_t y, int32_t w, uint8_t version = 1)
	{
		for (; version <= 40; ++version)
		{
			QRCode qr;
			std::vector<uint8_t> buffer(lgfx_qrcode_getBufferSize(version));
			if (lgfx_qrcode_initText(&qr, buffer.data(), version, 0, text) != 0) continue;
			int32_t thickness = w / qr.size, offset = (w - qr.size * thickness) / 2;
			fillRect(x, y, w, w, TFT_WHITE);
			for (int iy = 0; iy < qr.size; iy++)
				for (int ix = 0; ix < qr.size; ix++)
					if (lgfx_qrcode_getModule(&qr, ix, iy))
						fillRect(x + offset + ix * thickness, y + offset + iy * thickness, thickness, thickness, TFT_BLACK);
			return;
		}
	}

	// Text with the classic 5x7 font (6x8 cell), transparent background
	void setTextSize(float s) { _textSize = std::max(1, (int)s); }
	void setTextColor(uint16_t c) { _textColor = c; }
	void setTextDatum(textdatum_t d) { _datum = d; }
	void drawString(const char* s, int32_t x, int32_t y)
	{
		const int32_t w = (int32_t)strlen(s) * 6 * _textSize, h = 8 * _textSize;
		const int d = (int)_datum;
		if ((d & 3) == 1) x -= w / 2; else if ((d & 3) == 2) x -= w;
		if ((d & 12) == 4) y -= h / 2; else if ((d & 12) == 8) y -= h;
		for (; *s; s++, x += 6 * _textSize)
		{
			const unsigned char* glyph = &glcdfont[(unsigned char)*s * 5];
			for (int i = 0; i < 5; i++)
				for (int j = 0; j < 8; j++)
					if (glyph[i] & (1 << j)) fillRect(x + i * _textSize, y + j * _textSize, _textSize, _textSize, _textColor);
		}
	}

protected:
	int32_t _w = 0, _h = 0;
	int _textSize = 1;
	uint16_t _textColor = 0xFFFF;
	textdatum_t _datum = textdatum_t::top_left;

	void Resize(int32_t w, int32_t h) { _w = w; _h = h; px.assign(size_t(w) * h, 0); }
};

class SimDisplay : public SimGfx
{
public:
	int panelW = 135, panelH = 240;   // native (rotation 0) size: M5StickC Plus; 240x320 for the Core2
	void setRotation(uint8_t r) { Resize((r & 1) ? panelH : panelW, (r & 1) ? panelW : panelH); }
	void setBrightness(uint8_t) {}
};

class M5Canvas : public SimGfx
{
public:
	explicit M5Canvas(SimDisplay* parent) : _parent(parent) {}
	void setColorDepth(int) {}
	void setPsram(bool) {}
	void* createSprite(int32_t w, int32_t h) { Resize(w, h); return px.data(); }
	void pushSprite(int32_t x, int32_t y)
	{
		for (int32_t j = 0; j < _h; j++)
			for (int32_t i = 0; i < _w; i++) _parent->drawPixel(x + i, y + j, px[size_t(j) * _w + i]);
	}

private:
	SimDisplay* _parent;
};

struct SimConfig {};

struct SimM5
{
	SimDisplay Display;
	m5::board_t board = m5::board_t::board_M5StickCPlus;

	SimConfig config() { return {}; }
	void begin(SimConfig) {}
	m5::board_t getBoard() const { return board; }
};

inline SimM5 M5;
