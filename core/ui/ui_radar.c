// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Tools > APRS > Stations heard, 0: the stations with a position around ours, north up (docs/spec/aprs.md 10). The outer
// ring is the range shown top left, the inner one half of it. A filled dot was heard directly, a hollow one through a
// digipeater; a station past the range sits on the ring. Up / Down pick a station (named at the bottom), 2 and 8 or
// the knob zoom, OK opens it, 0 goes back to the list. Nothing here is stored: the range follows the farthest station
// until a zoom, and again once zoomed back to it
#include <string.h>
#include "ui_nav.h"
#include "ui_svc_aprs.h"
#include "fmt.h"
#include "i18n.h"
#include "config.h"

#if CONFIG_APRS_RADAR
#include "radar.h"

#define AUTO	0xFFu
static uint8_t zoom = AUTO;	// the range picked, AUTO for the one that fits
static uint8_t shown;		// the range on the screen

static void radar_enter(void) { zoom = AUTO; }

// The range that fits every station
static uint8_t fit(void)
{
	aprs_station_t s;
	uint32_t m, far = 0;
	uint16_t deg;
	for (uint8_t i = 0; i < ui_svc_aprs_station_count(); i++) {
		if (ui_svc_aprs_station(i, &s) && ui_svc_aprs_range(&s, &m, &deg) && m >= far) {
			far = m + 1u;
		}
	}
	return far == 0 ? RADAR_NOTHING : radar_fit(far - 1u);
}

// The next station on the radar from the one picked, dir 1 or -1 (0: the one picked, or the newest when it isn't there)
static void pick(int dir)
{
	const uint8_t n = ui_svc_aprs_station_count();
	aprs_station_t s;
	uint32_t m;
	uint16_t deg;
	int at = -1;
	for (uint8_t i = 0; i < n && at < 0; i++) {
		if (ui_svc_aprs_station(i, &s) && strcmp(s.call, ui_aprs_station_call) == 0 && ui_svc_aprs_range(&s, &m, &deg)) {
			at = i;
		}
	}
	if (at >= 0 && dir == 0) {
		return;
	}
	if (at < 0) {
		at = dir < 0 ? 0 : n - 1;	// the step below lands on the newest, or the oldest going up
		dir = dir < 0 ? -1 : 1;
	}
	for (uint8_t k = 0; k < n; k++) {
		at = (at + dir + n) % n;
		if (ui_svc_aprs_station((uint8_t)at, &s) && ui_svc_aprs_range(&s, &m, &deg)) {
			str_copy(ui_aprs_station_call, UI_APRS_CALL_SIZE, s.call);
			return;
		}
	}
	ui_aprs_station_call[0] = 0;
}

// in: closer
static void zoom_by(bool in)
{
	uint8_t z = shown;
	if (in ? z > 0 : z < RADAR_RANGES - 1u) {
		z = (uint8_t)(in ? z - 1u : z + 1u);
	}
	zoom = z == fit() ? AUTO : z;
	ui_dirty();
}

static bool radar_key(const input_event_t *ev)
{
	if (ev->action == ACT_ENC_STEP) {
		zoom_by(ev->value > 0);
		return true;
	}
	if (ev->gesture != GESTURE_PRESS && ev->gesture != GESTURE_LONG && ev->gesture != GESTURE_REPEAT) {
		return false;
	}
	switch (ev->action) {
	case ACT_NAV_UP:
	case ACT_NAV_DOWN:
		pick(ev->action == ACT_NAV_UP ? -1 : 1);
		ui_dirty();
		return true;
	case ACT_DIGIT_2:
	case ACT_DIGIT_8: zoom_by(ev->action == ACT_DIGIT_2); return true;
	case ACT_DIGIT_0: ui_pop(); return true;
	case ACT_SELECT:
		pick(0);
		if (ui_aprs_station_call[0] != 0) {
			ui_push(SCR_APRS_STATION, 0);
		}
		return true;
	default:
		return ev->action >= ACT_DIGIT_0 && ev->action <= ACT_DIGIT_9;	// the others would open Find
	}
}

static void radar_draw(void)
{
	char text[32], fit_text[32];
	sbuf_t b;
	const int w = gfx_width();
	const font_t *f = ui_layout.small, *t = ui_layout.tiny;
	gfx_clear(ui_col.bg);
	const int top = ui_draw_top(ui_view(), &ui_st, TR(APRS_TITLE_RADAR, "Radar"), "") + 1;
	const int line_y = ui_layout.hint_y - f->h - 1;
	const int h = line_y - top - 1, r = (h < w ? h : w) / 2 - 2, cx = w / 2, cy = top + r + 1;
	pick(0);
	shown = zoom == AUTO ? fit() : zoom;
	const uint32_t range = radar_ranges[shown];

	plot_circle(cx, cy, r, ui_col.line);
	plot_circle(cx, cy, r / 2, ui_col.line);
	gfx_hline(cx - 3, cy, 7, ui_col.fg);
	gfx_vline(cx, cy - 3, 7, ui_col.fg);
	gfx_text(t, cx - gfx_text_width(t, "N") / 2, cy - r + 2, "N", ui_col.dim);

	const int dot = r >= 40 ? 2 : 1;
	uint8_t unplaced = 0;
	bool no_position = false;
	aprs_station_t s;
	sb_init(&b, text, sizeof text);
	for (uint8_t i = 0; i < ui_svc_aprs_station_count(); i++) {
		uint32_t m;
		uint16_t deg;
		int x, y;
		if (!ui_svc_aprs_station(i, &s)) {
			break;
		}
		if (!ui_svc_aprs_range(&s, &m, &deg)) {
			unplaced++;
			no_position = no_position || s.has_pos;
			continue;
		}
		const bool past = radar_xy(m, deg, range, r, &x, &y);
		const bool picked = strcmp(s.call, ui_aprs_station_call) == 0;
		const color_t c = picked ? ui_col.fg : past ? ui_col.dim : s.direct ? ui_col.rx : ui_col.warn;
		if (s.direct) {
			plot_disc(cx + x, cy + y, dot, c);
		} else {
			plot_circle(cx + x, cy + y, dot, c);
		}
		if (picked) {
			plot_circle(cx + x, cy + y, dot + 3, ui_col.fg);
			sb_str(&b, s.call);
			sb_chr(&b, ' ');
			sb_range(&b, m, deg);
		}
	}
	if (text[0] == 0) {
		sb_str(&b, no_position ? TR(APRS_RADAR_NO_POSITION, "No position yet") :
			unplaced > 0 ? TR(APRS_RADAR_NONE_PLACED, "None has a position") :
			TR(APRS_EMPTY_NOTHING_HEARD, "Nothing heard yet"));
	}
	gfx_text_fit(f, text, w - 2, fit_text, sizeof fit_text);
	gfx_text(f, (w - gfx_text_width(f, fit_text)) / 2, line_y, fit_text, ui_col.fg);

	sb_init(&b, text, sizeof text);
	sb_u32(&b, range < 1000u ? range : range / 1000u, 1);
	sb_str(&b, range < 1000u ? " m" : " km");
	gfx_text(t, 1, top, text, zoom == AUTO ? ui_col.dim : ui_col.warn);
	if (unplaced > 0) {		// heard, but nowhere to put them
		sb_init(&b, text, sizeof text);
		sb_chr(&b, '+');
		sb_u32(&b, unplaced, 1);
		gfx_text(t, w - 1 - gfx_text_width(t, text), top, text, ui_col.dim);
	}
	ui_draw_bottom(&ui_st, TR(APRS_HINT_RADAR, "OK open  2 8 zoom  0 list"));
}

const ui_scr_def_t ui_radar_screen = {
	.name = "aprs-radar", .flags = SF_FIELD, .prefix = TRN(APRS_TITLE_RADAR, "Radar"),
	.key = radar_key, .draw = radar_draw, .enter = radar_enter,
};
#endif
