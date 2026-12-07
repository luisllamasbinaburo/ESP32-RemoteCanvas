/***************************************************
Copyright (c) 2020-2026 Luis Llamas
(www.luisllamas.es)

Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.
****************************************************/

// Screens drawn by the device itself: "connecting" and the info screen with the address and a QR code.
// They work on any screen size (portrait on the M5StickC Plus, landscape on the Core2).
#pragma once

#include <M5Unified.h>

struct NetworkInfo
{
	bool accessPoint = false;    // true: the device runs its own WiFi network
	const char* ssid = "";       // the network the device is on (or its own one)
	const char* password = "";   // only shown in access point mode
	const char* ip = "";
	const char* hostname = "";   // mDNS name, without ".local"
	int clients = 0;
};

namespace StatusScreen
{
	void drawConnecting(const char* ssid, int step);
	void drawInfo(const NetworkInfo& info);
}
