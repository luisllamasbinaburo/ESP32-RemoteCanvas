/***************************************************
Copyright (c) 2020-2026 Luis Llamas
(www.luisllamas.es)

Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.
****************************************************/

// The drawing protocol: turns WebSocket messages into drawing calls on an off-screen canvas.
// It knows nothing about the network, so the PC simulator runs exactly this code.
//
//   text   one JSON command, or a JSON array of commands: {"cmd":"line","x0":0,...}
//   binary an RGB565 image block: [1][flags][x][y][w][h] (uint16 little endian) + w*h pixels
//
// Nothing reaches the screen until a "push" command (or the push flag of an image), so a
// whole frame is drawn off-screen and shown at once, without flicker. See docs/protocol.md.
#pragma once

#include <M5Unified.h>
#include <ArduinoJson.h>

// What the caller has to do after handling a message
struct ProtocolResult
{
	bool push = false;       // copy the canvas to the screen
	bool info = false;       // answer with the "hello" message
	char error[96] = "";     // not empty: tell the client what was wrong
};

class CanvasProtocol
{
public:
	static constexpr uint8_t IMAGE_BLOCK = 1;    // first byte of a binary image message
	static constexpr uint8_t FLAG_PUSH = 0x01;   // push the canvas after drawing the image
	static constexpr size_t IMAGE_HEADER = 10;

	explicit CanvasProtocol(M5Canvas& canvas) : _canvas(canvas) {}

	// json is parsed in place (it must stay writable during the call)
	ProtocolResult handleText(char* json, size_t length);
	ProtocolResult handleBinary(const uint8_t* data, size_t length);

	// "#RRGGBB", "#RGB" or a raw RGB565 number
	static bool parseColor(JsonVariantConst value, uint16_t& color);

private:
	M5Canvas& _canvas;

	void run(JsonObjectConst cmd, ProtocolResult& result);
};
