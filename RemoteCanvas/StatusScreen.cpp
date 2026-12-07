/***************************************************
Copyright (c) 2020-2026 Luis Llamas
(www.luisllamas.es)

Licensed under the Apache License, Version 2.0. See the LICENSE file in the root of the repository.
****************************************************/

#include "StatusScreen.h"
#include <algorithm>
#include <stdio.h>

namespace
{
	constexpr uint16_t BACKGROUND = 0x0000;
	constexpr uint16_t ACCENT = 0xFD20;   // orange
	constexpr uint16_t TEXT = 0xFFFF;
	constexpr uint16_t MUTED = 0x8C71;    // grey

	int Header()
	{
		auto& d = M5.Display;
		const bool wide = d.width() > d.height();
		const int h = wide ? 26 : 20;
		d.fillScreen(BACKGROUND);
		d.fillRect(0, 0, d.width(), h, ACCENT);
		d.setTextDatum(textdatum_t::middle_center);
		d.setTextSize(wide ? 2 : 1);
		d.setTextColor(BACKGROUND);
		d.drawString("RemoteCanvas", d.width() / 2, h / 2);
		return h;
	}

	// Lines of text, centred in portrait or left aligned next to the QR code in landscape
	struct TextColumn
	{
		int x, y;
		bool centred;

		void line(const char* s, uint16_t color, int gapAfter = 4)
		{
			auto& d = M5.Display;
			d.setTextSize(1);
			d.setTextColor(color);
			d.setTextDatum(centred ? textdatum_t::top_center : textdatum_t::top_left);
			d.drawString(s, x, y);
			y += 8 + gapAfter;
		}
	};
}

void StatusScreen::drawConnecting(const char* ssid, int step)
{
	auto& d = M5.Display;
	Header();
	TextColumn col{ d.width() / 2, d.height() / 2 - 24, true };
	col.line("Connecting to", MUTED);
	col.line(ssid, TEXT, 12);

	// A row of dots that fills up while we wait
	for (int i = 0; i < 5; i++)
		d.fillCircle(d.width() / 2 - 24 + i * 12, col.y + 4, 3, i <= step % 5 ? ACCENT : 0x2104);
}

void StatusScreen::drawInfo(const NetworkInfo& info)
{
	auto& d = M5.Display;
	const int headerH = Header();
	const bool wide = d.width() > d.height();

	// QR code: in access point mode it joins the WiFi, otherwise it opens the drawing page
	char qr[128], line[64];
	if (info.accessPoint)
		snprintf(qr, sizeof(qr), "WIFI:T:WPA;S:%s;P:%s;;", info.ssid, info.password);
	else
		snprintf(qr, sizeof(qr), "http://%s/", info.ip);

	const int margin = 8;
	// Leave room for the text: below the code in portrait, beside it in landscape
	const int qrSize = wide ? d.height() - headerH - 2 * margin - 16
	                        : std::min<int>(d.width() - 2 * margin, d.height() - headerH - 120);
	const int qrX = wide ? margin : (d.width() - qrSize) / 2, qrY = headerH + margin;
	d.qrcode(qr, qrX, qrY, qrSize, 1);

	TextColumn col = wide ? TextColumn{ qrX + qrSize + margin, qrY + 4, false }
	                      : TextColumn{ d.width() / 2, qrY + qrSize + margin, true };

	if (info.accessPoint)
	{
		col.line("Scan to join WiFi", ACCENT);
		col.line(info.ssid, TEXT, 2);
		snprintf(line, sizeof(line), "pass %s", info.password);
		col.line(line, MUTED, 10);
		col.line("then open", MUTED, 2);
		col.line(info.ip, TEXT, 10);
	}
	else
	{
		col.line("Scan to draw", ACCENT);
		col.line(info.ip, TEXT, 2);
		snprintf(line, sizeof(line), "%s.local", info.hostname);
		col.line(line, MUTED, 10);
		snprintf(line, sizeof(line), "WiFi %s", info.ssid);
		col.line(line, MUTED, 10);
	}

	snprintf(line, sizeof(line), info.clients == 1 ? "1 client" : "%d clients", info.clients);
	col.line(line, info.clients > 0 ? 0x07E0 : MUTED);

	// Hint at the bottom
	d.setTextSize(1);
	d.setTextColor(0x4208);
	d.setTextDatum(textdatum_t::bottom_center);
	d.drawString("hold B: canvas / info", d.width() / 2, d.height() - 3);
}
