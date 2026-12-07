/***************************************************
Copyright (c) 2020-2026 Luis Llamas
(www.luisllamas.es)

Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.
****************************************************/

// RemoteCanvas: turn the screen of an M5Stack device into a canvas you draw on over WiFi.
//
// - Open http://remotecanvas.local (or scan the QR code on the screen) and draw with your finger.
// - Or draw from any language through a WebSocket on port 81: JSON commands and RGB565 images.
//   The pc/ folder has a .NET client with demos. The protocol is in docs/protocol.md.
// - Buttons A and B are sent to every connected client, so a program on the PC can react to them.
//   Holding B shows or hides the info screen (address + QR code).

#include <M5Unified.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <WebSocketsServer.h>   // "WebSockets" library by Markus Sattler (links2004)

#include "Config.h"
#include "CanvasProtocol.h"
#include "StatusScreen.h"
#include "WebPage.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy secrets.example.h to secrets.h and write your WiFi name and password in it"
#endif

M5Canvas canvas(&M5.Display);
CanvasProtocol protocol(canvas);
WebServer http(HTTP_PORT);
WebSocketsServer ws(WS_PORT);

NetworkInfo network;
char ipText[16], apSsid[32];
bool showingInfo = true;
int shownClients = -1;   // client count on the info screen, to redraw it when it changes

// ---------------------------------------------------------------- network

void startNetwork()
{
	WiFi.mode(WIFI_STA);
	WiFi.setHostname(DEVICE_HOSTNAME);
	WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

	const uint32_t start = millis();
	for (int step = 0; WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS; step++)
	{
		StatusScreen::drawConnecting(WIFI_SSID, step);
		delay(250);
	}

	if (WiFi.status() == WL_CONNECTED)
	{
		network.accessPoint = false;
		network.ssid = WIFI_SSID;
		snprintf(ipText, sizeof(ipText), "%s", WiFi.localIP().toString().c_str());
	}
	else
	{
		// No router: become one, so the canvas still works anywhere (a talk, a fair, the park)
		uint8_t mac[6];
		WiFi.macAddress(mac);
		snprintf(apSsid, sizeof(apSsid), "RemoteCanvas-%02X%02X", mac[4], mac[5]);
		WiFi.disconnect(true);
		WiFi.mode(WIFI_AP);
		WiFi.softAP(apSsid, AP_PASSWORD);
		network.accessPoint = true;
		network.ssid = apSsid;
		network.password = AP_PASSWORD;
		snprintf(ipText, sizeof(ipText), "%s", WiFi.softAPIP().toString().c_str());
	}
	network.ip = ipText;
	network.hostname = DEVICE_HOSTNAME;
	Serial.printf("RemoteCanvas at http://%s/ (ws://%s:%d/)\n", ipText, ipText, WS_PORT);

	if (MDNS.begin(DEVICE_HOSTNAME))
	{
		MDNS.addService("http", "tcp", HTTP_PORT);
		MDNS.addService("ws", "tcp", WS_PORT);
	}
}

// ---------------------------------------------------------------- WebSocket

// {"event":"hello",...}: sent to every new client so it knows the canvas size
void sendHello(uint8_t client)
{
	char msg[160];
	snprintf(msg, sizeof(msg),
	         "{\"event\":\"hello\",\"width\":%d,\"height\":%d,\"version\":%d,\"maxMessage\":%d}",
	         (int)canvas.width(), (int)canvas.height(), PROTOCOL_VERSION, (int)WEBSOCKETS_MAX_DATA_SIZE);
	ws.sendTXT(client, msg);
}

void showCanvas()
{
	showingInfo = false;
	canvas.pushSprite(0, 0);
}

void showInfo()
{
	showingInfo = true;
	network.clients = ws.connectedClients();
	shownClients = network.clients;
	StatusScreen::drawInfo(network);
}

void handleResult(uint8_t client, const ProtocolResult& result)
{
	if (result.error[0])
	{
		char msg[160];
		snprintf(msg, sizeof(msg), "{\"event\":\"error\",\"message\":\"%s\"}", result.error);
		ws.sendTXT(client, msg);
	}
	if (result.info) sendHello(client);
	if (result.push) showCanvas();   // drawing hides the info screen
}

void onWebSocketEvent(uint8_t client, WStype_t type, uint8_t* payload, size_t length)
{
	switch (type)
	{
	case WStype_CONNECTED:
		sendHello(client);
		break;
	case WStype_TEXT:
		handleResult(client, protocol.handleText((char*)payload, length));
		break;
	case WStype_BIN:
		handleResult(client, protocol.handleBinary(payload, length));
		break;
	default:
		break;
	}
}

// {"event":"button","button":"A","action":"click"}
void sendButton(const char* button, const char* action)
{
	char msg[80];
	snprintf(msg, sizeof(msg), "{\"event\":\"button\",\"button\":\"%s\",\"action\":\"%s\"}", button, action);
	ws.broadcastTXT(msg);
}

// ---------------------------------------------------------------- setup / loop

void setup()
{
	auto cfg = M5.config();
	M5.begin(cfg);
	Serial.begin(115200);

	int rotation = DISPLAY_ROTATION;
	if (rotation < 0)   // portrait on the tall sticks, landscape on the rest
	{
		auto board = M5.getBoard();
		bool stick = board == m5::board_t::board_M5StickC || board == m5::board_t::board_M5StickCPlus ||
		             board == m5::board_t::board_M5StickCPlus2;
		rotation = stick ? 0 : 1;
	}
	M5.Display.setRotation(rotation);

	// The canvas is a full-screen off-screen copy: clients draw on it, "push" shows it
	canvas.setColorDepth(16);
	canvas.setPsram(psramFound());
	if (!canvas.createSprite(M5.Display.width(), M5.Display.height()))
	{
		M5.Display.drawString("Not enough memory for the canvas", 4, 4);
		for (;;) delay(1000);
	}
	canvas.fillScreen(TFT_BLACK);

	// A hold is reported once, after INFO_HOLD_MS; a shorter press is a click
	M5.BtnA.setHoldThresh(INFO_HOLD_MS);
	M5.BtnB.setHoldThresh(INFO_HOLD_MS);

	startNetwork();

	http.on("/", HTTP_GET, []() { http.send_P(200, "text/html", WEB_PAGE); });
	http.onNotFound([]() { http.send(404, "text/plain", "Not found"); });
	http.begin();

	ws.begin();
	ws.onEvent(onWebSocketEvent);

	showInfo();
}

void loop()
{
	M5.update();
	http.handleClient();
	ws.loop();

	if (M5.BtnA.wasClicked()) sendButton("A", "click");
	if (M5.BtnB.wasClicked()) sendButton("B", "click");
	if (M5.BtnA.wasHold()) sendButton("A", "hold");
	if (M5.BtnB.wasHold())
	{
		sendButton("B", "hold");
		showingInfo ? showCanvas() : showInfo();
	}

	// Keep the client count on the info screen up to date
	if (showingInfo && ws.connectedClients() != shownClients) showInfo();

	delay(1);
}
