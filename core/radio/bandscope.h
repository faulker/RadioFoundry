// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The bandscope's sweep (CONFIG_BANDSCOPE; docs/spec/radio-features.md): which frequency to read next and the level of
// each bar. No hardware here: the radio task (radio_sm.c) tunes and reads, the UI (ui_bandscope.c) draws.
//
// One writer per field: the radio task writes all but the cursor. The other tasks read single
// aligned values, so a bar may be one sweep newer than its neighbor and nothing needs a lock
#ifndef RADIO_BANDSCOPE_H
#define RADIO_BANDSCOPE_H

#include <stdbool.h>
#include <stdint.h>

#define BANDSCOPE_BINS		80u
#define BANDSCOPE_POINT_HZ	25000u	// points are this far apart at most: the receiver's wider bandwidth
#define BANDSCOPE_WIDTH_MAX	(255u * BANDSCOPE_POINT_HZ)
#define BANDSCOPE_LEVEL_0	(-150)	// dBm at level 0, which also means not read or out of the radio's bands
// From a retune to the reading, with the narrow and the wide receiver bandwidth; a board define overrides them. Too
// short, noise reads high and hides weak signals, though strong ones read right (measured on an AT1846S:
// docs/testing/d878uv-bringup.md)
#ifndef BANDSCOPE_SETTLE_MS
#define BANDSCOPE_SETTLE_MS	20u
#endif
#ifndef BANDSCOPE_SETTLE_WIDE_MS
#define BANDSCOPE_SETTLE_WIDE_MS	30u
#endif
#define BANDSCOPE_WIDE(width_hz)	((width_hz) > 12500u)	// bars read with the wide bandwidth

typedef struct {
	volatile bool running;			// the sweep has the receiver
	volatile bool listening;		// ... and is paused on the cursor, audio on
	volatile uint8_t level[BANDSCOPE_BINS];	// dBm - BANDSCOPE_LEVEL_0
	volatile uint8_t peak[BANDSCOPE_BINS];	// the point of the bar with the signal; the first when it is only noise
	volatile uint8_t bin;			// the bar being read
	volatile uint32_t width_hz;		// a bar's
	volatile uint32_t center_hz;		// the middle bar's (BANDSCOPE_BINS / 2) first point
	volatile uint32_t sweeps;
	volatile uint32_t sweep_ms;		// how long the last one took
	volatile uint32_t cursor_hz;		// from the UI: where to listen
	// The radio task's own
	uint8_t point, first, best, best_point;
	uint32_t begun_ms, tuned_ms, listen_hz;
} bandscope_t;

extern bandscope_t bandscope;

// The narrowest bar at least this wide that keeps the points on channel steps: 5, 12.5 or a multiple of 25 kHz
uint32_t bandscope_width(uint32_t hz);
uint8_t bandscope_points(uint32_t width_hz);	// frequencies read in a bar, evenly apart from its own frequency up
uint32_t bandscope_hz(uint8_t bin, uint8_t point);	// at the sweep's center and width
// A new sweep from the first bar, the old bars forgotten
void bandscope_begin(uint32_t center_hz, uint32_t width_hz, uint32_t now_ms);
// The reading at the current point (dbm: BANDSCOPE_LEVEL_0 or less when there is none), and on to the next point
void bandscope_put(int dbm, uint32_t now_ms);

// The loud signals the sweeps found, strongest first: a bar BANDSCOPE_LOUD_OVER dB over the noise (the middle bar when
// they are sorted by level) and no weaker than the bars beside it. One that ends stays, with now false; a full list
// gives up its weakest. The UI task's own: it takes the bars in after each sweep
#define BANDSCOPE_LOUD_MAX	8u
#define BANDSCOPE_LOUD_OVER	10u
typedef struct {
	uint32_t hz;
	uint8_t level;		// the strongest seen, as bandscope_t's
	bool now;		// in the last sweep
} bandscope_loud_t;
typedef struct {
	bandscope_loud_t row[BANDSCOPE_LOUD_MAX];
	uint8_t count;
} bandscope_loud_list_t;
void bandscope_loud_add(bandscope_loud_list_t *l);

#endif
