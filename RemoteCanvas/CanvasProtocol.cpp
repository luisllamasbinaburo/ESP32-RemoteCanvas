/***************************************************
Copyright (c) 2020-2026 Luis Llamas
(www.luisllamas.es)

Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.
****************************************************/

#include "CanvasProtocol.h"
#include "Config.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// One document reused for every message, so the heap is not fragmented
#if ARDUINOJSON_VERSION_MAJOR >= 7
static JsonDocument doc;
#else
static DynamicJsonDocument doc(JSON_CAPACITY);
#endif

// Coordinates and sizes are clamped: a typo like r = 100000 must not freeze the device
static constexpr int32_t COORD_LIMIT = 4096;

static int32_t Coord(JsonObjectConst cmd, const char* key, int32_t fallback = 0)
{
	float v = cmd[key] | (float)fallback;   // accepts 12 and 12.4
	return v < -COORD_LIMIT ? -COORD_LIMIT : (v > COORD_LIMIT ? COORD_LIMIT : (int32_t)lroundf(v));
}

static int HexDigit(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

bool CanvasProtocol::parseColor(JsonVariantConst value, uint16_t& color)
{
	if (value.is<int>())
	{
		int v = value.as<int>();
		if (v < 0 || v > 0xFFFF) return false;
		color = (uint16_t)v;
		return true;
	}

	const char* s = value.as<const char*>();
	if (!s || s[0] != '#') return false;
	size_t n = strlen(s + 1);
	if (n != 3 && n != 6) return false;

	uint8_t rgb[3];
	for (int i = 0; i < 3; i++)
	{
		int hi = HexDigit(n == 6 ? s[1 + i * 2] : s[1 + i]);
		int lo = HexDigit(n == 6 ? s[2 + i * 2] : s[1 + i]);   // #RGB means #RRGGBB
		if (hi < 0 || lo < 0) return false;
		rgb[i] = (uint8_t)(hi * 16 + lo);
	}
	color = (uint16_t)(((rgb[0] & 0xF8) << 8) | ((rgb[1] & 0xFC) << 3) | (rgb[2] >> 3));
	return true;
}

ProtocolResult CanvasProtocol::handleText(char* json, size_t length)
{
	ProtocolResult result;
	DeserializationError error = deserializeJson(doc, json, length);
	if (error)
	{
		snprintf(result.error, sizeof(result.error), "invalid JSON: %s", error.c_str());
		return result;
	}

	if (doc.is<JsonArrayConst>())
	{
		for (JsonObjectConst cmd : doc.as<JsonArrayConst>())
		{
			run(cmd, result);
			if (result.error[0]) break;
		}
	}
	else
	{
		run(doc.as<JsonObjectConst>(), result);
	}
	return result;
}

void CanvasProtocol::run(JsonObjectConst cmd, ProtocolResult& result)
{
	const char* name = cmd["cmd"] | "";
	const bool fill = cmd["fill"] | false;

	// Shapes are white unless told otherwise, the background is black
	uint16_t color = strcmp(name, "clear") == 0 ? 0x0000 : 0xFFFF;
	if (!cmd["color"].isNull() && !parseColor(cmd["color"], color))
	{
		snprintf(result.error, sizeof(result.error), "%s: bad color", name);
		return;
	}

	if (strcmp(name, "clear") == 0)
	{
		_canvas.fillScreen(color);
	}
	else if (strcmp(name, "pixel") == 0)
	{
		_canvas.drawPixel(Coord(cmd, "x"), Coord(cmd, "y"), color);
	}
	else if (strcmp(name, "line") == 0)
	{
		int32_t x0 = Coord(cmd, "x0"), y0 = Coord(cmd, "y0"), x1 = Coord(cmd, "x1"), y1 = Coord(cmd, "y1");
		float width = cmd["width"] | 1.0f;
		if (width <= 1.0f)
			_canvas.drawLine(x0, y0, x1, y1, color);
		else   // anti-aliased line with round ends: strokes from the web page look smooth
			_canvas.drawWideLine(x0, y0, x1, y1, (width > 200 ? 200 : width) / 2.0f, color);
	}
	else if (strcmp(name, "rect") == 0)
	{
		int32_t x = Coord(cmd, "x"), y = Coord(cmd, "y"), w = Coord(cmd, "w"), h = Coord(cmd, "h"), r = Coord(cmd, "radius");
		if (r > 0)
			fill ? _canvas.fillRoundRect(x, y, w, h, r, color) : _canvas.drawRoundRect(x, y, w, h, r, color);
		else
			fill ? _canvas.fillRect(x, y, w, h, color) : _canvas.drawRect(x, y, w, h, color);
	}
	else if (strcmp(name, "circle") == 0)
	{
		int32_t x = Coord(cmd, "x"), y = Coord(cmd, "y"), r = Coord(cmd, "r");
		fill ? _canvas.fillCircle(x, y, r, color) : _canvas.drawCircle(x, y, r, color);
	}
	else if (strcmp(name, "triangle") == 0)
	{
		int32_t x0 = Coord(cmd, "x0"), y0 = Coord(cmd, "y0"), x1 = Coord(cmd, "x1"), y1 = Coord(cmd, "y1");
		int32_t x2 = Coord(cmd, "x2"), y2 = Coord(cmd, "y2");
		fill ? _canvas.fillTriangle(x0, y0, x1, y1, x2, y2, color) : _canvas.drawTriangle(x0, y0, x1, y1, x2, y2, color);
	}
	else if (strcmp(name, "text") == 0)
	{
		// x is the left edge, the centre or the right edge of the text, depending on "align"
		const char* align = cmd["align"] | "left";
		textdatum_t datum = strcmp(align, "center") == 0 ? textdatum_t::top_center
		                  : strcmp(align, "right") == 0 ? textdatum_t::top_right
		                  : textdatum_t::top_left;
		int size = cmd["size"] | 1;
		_canvas.setTextDatum(datum);
		_canvas.setTextSize(size < 1 ? 1 : (size > 8 ? 8 : size));
		_canvas.setTextColor(color);
		_canvas.drawString(cmd["text"] | "", Coord(cmd, "x"), Coord(cmd, "y"));
	}
	else if (strcmp(name, "push") == 0)
	{
		result.push = true;
	}
	else if (strcmp(name, "brightness") == 0)
	{
		int value = cmd["value"] | 128;
		M5.Display.setBrightness((uint8_t)(value < 0 ? 0 : (value > 255 ? 255 : value)));
	}
	else if (strcmp(name, "info") == 0)
	{
		result.info = true;
	}
	else
	{
		snprintf(result.error, sizeof(result.error), "unknown cmd '%.40s'", name);
	}
}

ProtocolResult CanvasProtocol::handleBinary(const uint8_t* data, size_t length)
{
	ProtocolResult result;
	if (length < IMAGE_HEADER || data[0] != IMAGE_BLOCK)
	{
		snprintf(result.error, sizeof(result.error), "unknown binary message");
		return result;
	}

	auto u16 = [data](size_t i) { return (int32_t)(data[i] | (data[i + 1] << 8)); };
	int32_t x = u16(2), y = u16(4), w = u16(6), h = u16(8);
	if (length != IMAGE_HEADER + (size_t)w * h * 2)
	{
		snprintf(result.error, sizeof(result.error), "image %dx%d needs %d bytes, got %d",
		         (int)w, (int)h, (int)(IMAGE_HEADER + w * h * 2), (int)length);
		return result;
	}

	// The pixels are RGB565 in little endian order, the native order of the ESP32: no conversion
	_canvas.pushImage(x, y, w, h, reinterpret_cast<const lgfx::rgb565_t*>(data + IMAGE_HEADER));
	result.push = (data[1] & FLAG_PUSH) != 0;
	return result;
}
