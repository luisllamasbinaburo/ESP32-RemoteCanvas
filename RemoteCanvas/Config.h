/***************************************************
Copyright (c) 2020-2026 Luis Llamas
(www.luisllamas.es)

Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.
****************************************************/

// Settings you may want to change. WiFi credentials live in secrets.h.
#pragma once

// Network name: the device answers at http://remotecanvas.local (mDNS)
#define DEVICE_HOSTNAME "remotecanvas"

// The drawing page is served on HTTP_PORT; clients draw through the WebSocket on WS_PORT
#define HTTP_PORT 80
#define WS_PORT 81

// If the WiFi in secrets.h does not answer in this time, the device opens its own access point
// (AP_SSID / AP_PASSWORD from secrets.h) so you can still connect to it.
#define WIFI_TIMEOUT_MS 15000

// Screen orientation: -1 = automatic (portrait on the M5StickC Plus, landscape on the Core2), or 0..3
#define DISPLAY_ROTATION -1

// Holding button B this long shows or hides the info screen (address + QR code)
#define INFO_HOLD_MS 1000

// Memory for one parsed JSON message (ArduinoJson 6). A WebSocket message is at most ~15 KB,
// and parsing in place takes about twice that.
#define JSON_CAPACITY 32768

// Protocol version reported in the "hello" message
#define PROTOCOL_VERSION 1
