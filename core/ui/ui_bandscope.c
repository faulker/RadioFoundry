// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Tools > Bandscope (CONFIG_BANDSCOPE): the band around the channel's receive frequency as bars. Up, Down and the knob
// move the cursor, 2 and 8 zoom, 4 and 6 move half a screen, 5 brings the cursor to the middle, 0 or the Monitor key
// listens there, OK puts the VFO on it, # takes a start and a stop frequency to show, 1 lists the loud signals. The radio task does the sweep (radio/bandscope.h)
#include "config.h"

#if CONFIG_BANDSCOPE
#include "ui_nav.h"
#include "ui_screens.h"
#include "gfx.h"
#include "fmt.h"
#include "radio/bandscope.h"

#define SCALE_LO	(-130)		// dBm at the graph's bottom and top
#define SCALE_HI	(-50)

static uint8_t cursor = BANDSCOPE_BINS / 2u;
static uint32_t width = 12500;		// a bar's
static uint32_t center;

// The range typed after #: ENTRY_DIGITS of the start and as many of the stop, in kHz
#define ENTRY_DIGITS	6u
static bool typing;
static uint8_t typed;			// digits so far, both numbers
static uint32_t entry[2];

// The list (1): the signals heard since the scope opened. picked is the row's frequency, as the rows change places
static bool listing;
static bandscope_loud_list_t loud;
static uint32_t sweeps_seen;
static uint32_t picked;
static uint16_t list_top;

// The frequency of a bar: where in it the level was read, which on a wide bar is the signal's own channel
static uint32_t bar_hz(uint8_t bin)
{
	return center + bin * width - BANDSCOPE_BINS / 2u * width + bandscope.peak[bin] * (width / bandscope_points(width));
}

// Sweep around hz, with the cursor on it
static void sweep(uint32_t hz)
{
	center = hz;
	cursor = BANDSCOPE_BINS / 2u;
	bandscope.cursor_hz = hz;
	sweeps_seen = 0;
	radio_req_bandscope(center, width);
}

static void scope_enter(void)
{
	typing = listing = false;
	loud.count = 0;
	picked = 0;
	sweep(ui_view()->ch.rx_hz);
}

static void scope_leave(void)
{
	radio_req_bandscope(0, 0);
}

static void move(int by)
{
	int c = (int)cursor + by;
	cursor = (uint8_t)(c < 0 ? 0 : c >= (int)BANDSCOPE_BINS ? (int)BANDSCOPE_BINS - 1 : c);
	bandscope.cursor_hz = bar_hz(cursor);
}

// Take the bars in once a sweep is done
static void loud_take(void)
{
	const uint32_t sweeps = bandscope.sweeps;
	if (sweeps != 0 && sweeps != sweeps_seen && bandscope.center_hz == center) {
		sweeps_seen = sweeps;
		bandscope_loud_add(&loud);
	}
}

// The list's row with the picked signal; the first when it is gone
static uint8_t loud_row(void)
{
	for (uint8_t i = 0; i < loud.count; i++) {
		if (loud.row[i].hz == picked) {
			return i;
		}
	}
	return 0;
}

static void loud_pick(uint8_t row)
{
	if (row < loud.count) {
		picked = bandscope.cursor_hz = loud.row[row].hz;
	}
}

// The VFO on hz, on Home. scope_leave gives the receiver back first: the requests run in order
static void tune_vfo(uint32_t hz)
{
	ui_go_home();
	radio_req_vfo(true);
	radio_req_vfo_set(hz);
}

// Keys in the list: Up, Down and the knob pick, OK puts the VFO there, 0 listens, 1 and Back show the bars again
static void list_key(const input_event_t *ev)
{
	const uint8_t row = loud_row();
	switch (ev->action) {
	case ACT_ENC_STEP:
	case ACT_NAV_UP:
	case ACT_NAV_DOWN: {
		const int by = ev->action == ACT_ENC_STEP ? ev->value : ev->action == ACT_NAV_UP ? -1 : 1;
		const int to = (int)row + by;
		loud_pick((uint8_t)(to < 0 ? 0 : to >= loud.count ? (loud.count != 0 ? loud.count - 1 : 0) : to));
		return;
	}
	case ACT_SELECT:
		if (loud.count != 0) {
			tune_vfo(loud.row[row].hz);
		}
		return;
	case ACT_DIGIT_0:
		loud_pick(row);
		if (loud.count != 0) {
			radio_req_monitor_latch(!bandscope.listening);
		}
		return;
	case ACT_DIGIT_1:
	case ACT_BACK:
		listing = false;
		if (loud.count != 0) {
			const uint32_t left = center - BANDSCOPE_BINS / 2u * width, hz = loud.row[row].hz;
			if (hz >= left && (hz - left) / width < BANDSCOPE_BINS) {
				cursor = (uint8_t)((hz - left) / width);
			}
		}
		move(0);
		return;
	default:
		return;
	}
}

static void loud_item(uint16_t i, ui_item_t *it)
{
	sbuf_t b;
	if (i >= loud.count) {
		return;
	}
	sb_init(&b, it->label, sizeof it->label);
	sb_freq(&b, loud.row[i].hz);
	sb_init(&b, it->value, sizeof it->value);
	sb_i32(&b, loud.row[i].level + BANDSCOPE_LEVEL_0);
	sb_str(&b, " dBm");
	if (!loud.row[i].now) {
		it->flags |= UI_ITEM_DIM;	// heard earlier
	}
}

// The range typed is complete: the narrowest bars that show all of it, its start at the left
static void show_range(void)
{
	typing = false;
	if (entry[1] <= entry[0] || entry[0] == 0) {
		ui_toast(TR(BANDSCOPE_BAD_RANGE, "The stop must be above the start"));
		return;
	}
	width = bandscope_width(((entry[1] - entry[0]) * 1000u + BANDSCOPE_BINS - 1u) / BANDSCOPE_BINS);
	sweep(entry[0] * 1000u + BANDSCOPE_BINS / 2u * width);
}

// Keys while the range is typed; Back takes a digit back, then ends the entry
static void type_key(const input_event_t *ev)
{
	const uint8_t which = typed >= ENTRY_DIGITS;
	if (ev->action >= ACT_DIGIT_0 && ev->action <= ACT_DIGIT_9) {
		entry[which] = entry[which] * 10u + (uint32_t)(ev->action - ACT_DIGIT_0);
		if (++typed >= 2u * ENTRY_DIGITS) {
			show_range();
		}
	} else if (ev->action == ACT_BACK) {
		if (typed == 0) {
			typing = false;
			return;
		}
		typed--;
		entry[typed >= ENTRY_DIGITS] /= 10u;
	}
}

static bool scope_key(const input_event_t *ev)
{
	if (ev->action == ACT_ENC_STEP && !listing) {
		move(ev->value);
		return true;
	}
	const uint32_t half = width * (BANDSCOPE_BINS / 2u);
	const bool again = ev->gesture == GESTURE_REPEAT;
	if (ev->action != ACT_ENC_STEP && ev->gesture != GESTURE_PRESS && ev->gesture != GESTURE_LONG && !again) {
		return false;
	}
	if (listing && ev->action != ACT_LOCK && ev->action != ACT_QUICK) {
		list_key(ev);
		return true;
	}
	if (typing && ev->action != ACT_LOCK) {
		type_key(ev);
		return true;
	}
	switch (ev->action) {
	case ACT_NAV_UP: move(again ? 4 : 1); return true;
	case ACT_NAV_DOWN: move(again ? -4 : -1); return true;
	case ACT_DIGIT_2:
	case ACT_DIGIT_8: {
		const uint32_t hz = bar_hz(cursor);
		// The next width of these, from a typed range's width too
		static const uint32_t widths[] = { 5000, 12500, 25000, 50000, 100000 };
		const uint8_t n = sizeof widths / sizeof widths[0];
		uint32_t next = width;
		for (uint8_t i = 0; i < n; i++) {
			const uint32_t in = widths[n - 1u - i], out = widths[i];
			if (next == width && (ev->action == ACT_DIGIT_2 ? in < width : out > width)) {
				next = ev->action == ACT_DIGIT_2 ? in : out;
			}
		}
		if (next != width) {
			width = next;
			sweep(hz);
		}
		return true;
	}
	case ACT_DIGIT_4:
		if (center > 2u * half) {
			sweep(center - half);
		}
		return true;
	case ACT_DIGIT_6:
		if (center < 1000000000u - 2u * half) {
			sweep(center + half);
		}
		return true;
	case ACT_DIGIT_5: sweep(bar_hz(cursor)); return true;
	case ACT_DIGIT_0: radio_req_monitor_latch(!bandscope.listening); return true;
	case ACT_DIGIT_1:
		listing = true;
		list_top = 0;
		picked = 0;
		return true;
	case ACT_CONTEXT:
		typing = true;
		typed = 0;
		entry[0] = entry[1] = 0;
		return true;
	case ACT_SELECT: tune_vfo(bar_hz(cursor)); return true;
	default:
		// The other digits would open Find, and A/B or the VFO key change a channel that isn't on the screen
		return ev->action != ACT_BACK && ev->action != ACT_QUICK && ev->action != ACT_LOCK;
	}
}

static void scope_draw(void)
{
	char text[24];
	sbuf_t b;
	const int w = gfx_width();
	loud_take();
	if (listing) {
		const ui_list_t l = { TR(BANDSCOPE_LOUD_TITLE, "Loud signals"), bandscope.listening ?
			TR(BANDSCOPE_LISTENING, "Listening") : NULL, NULL, NULL, loud.count, loud_row(), &list_top, loud_item,
			TR(BANDSCOPE_LOUD_NONE, "None yet: still looking"), TR(BANDSCOPE_LOUD_HINT, "OK tune  0=hear  Back") };
		ui_draw_list(ui_view(), &ui_st, &l);
		return;
	}
	gfx_clear(ui_col.bg);
	int y = ui_draw_top(ui_view(), &ui_st, TR(TITLE_BANDSCOPE, "Bandscope"), "") + 1;
	const font_t *f = ui_layout.small;

	sb_init(&b, text, sizeof text);
	if (typing) {
		const uint8_t which = typed >= ENTRY_DIGITS;
		const uint8_t n = (uint8_t)(typed - which * ENTRY_DIGITS);
		sb_str(&b, which ? TR(BANDSCOPE_STOP, "Stop ") : TR(BANDSCOPE_START, "Start "));
		if (n != 0) {
			sb_u32(&b, entry[which], n);
		}
		for (uint8_t i = n; i < ENTRY_DIGITS; i++) {
			sb_chr(&b, '-');
		}
	} else {
		sb_freq(&b, bar_hz(cursor));
	}
	gfx_text(ui_layout.medium, 2, y, text, bandscope.listening ? ui_col.rx : ui_col.fg);
	sb_init(&b, text, sizeof text);
	if (!typing && bandscope.level[cursor] != 0) {
		sb_i32(&b, bandscope.level[cursor] + BANDSCOPE_LEVEL_0);
		sb_str(&b, " dBm");
	}
	gfx_text(f, w - 2 - gfx_text_width(f, text), y, text, ui_col.fg);
	y += ui_layout.medium->h + 1;

	const int base = ui_layout.hint_y - f->h - 3, top = base - y;
	const int bar_w = w / (int)BANDSCOPE_BINS, x0 = (w - bar_w * (int)BANDSCOPE_BINS) / 2;
	gfx_vline(x0 + cursor * bar_w + bar_w / 2, y, top, ui_col.focus);
	for (uint8_t i = 0; i < BANDSCOPE_BINS; i++) {
		int over = bandscope.level[i] + BANDSCOPE_LEVEL_0 - SCALE_LO;
		int h = over <= 0 ? 0 : over * top / (SCALE_HI - SCALE_LO);
		h = h > top ? top : h;
		if (h > 0) {
			gfx_fill(x0 + i * bar_w, base - h, bar_w, h, i == cursor ? ui_col.fg : ui_col.rx);
		}
	}
	gfx_hline(0, base, w, ui_col.line);
	if (bandscope.running && !bandscope.listening) {
		gfx_fill(x0 + bandscope.bin * bar_w, base, bar_w, 2, ui_col.warn);	// where the sweep is
	}

	sb_init(&b, text, sizeof text);
	sb_u32(&b, width / 100u * BANDSCOPE_BINS / 10u, 1);
	sb_str(&b, " kHz");
	gfx_text(f, 2, base + 3, text, ui_col.dim);
	const char *state = !bandscope.running ? TR(BANDSCOPE_STOPPED, "Stopped") :
			    bandscope.listening ? TR(BANDSCOPE_LISTENING, "Listening") : "";
	gfx_text(f, w - 2 - gfx_text_width(f, state), base + 3, state, bandscope.listening ? ui_col.rx : ui_col.warn);
	ui_draw_bottom(&ui_st, typing ? TR(BANDSCOPE_HINT_RANGE, "Six digits each: 446000") :
		       TR(BANDSCOPE_HINT, TEXT_ALT_OPEN "1=list  2/8=zoom  0=hear  #=range"
			TEXT_ALT_NEXT "1=list  2/8=zoom  0=hear" TEXT_ALT_CLOSE));
}

const ui_scr_def_t ui_bandscope_screen = {
	.name = "bandscope", .flags = SF_FIELD, .prefix = TRN(TITLE_BANDSCOPE, "Bandscope"),
	.key = scope_key, .draw = scope_draw, .enter = scope_enter, .leave = scope_leave,
};
#endif
