// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The nearby scan's list (nearby.h)
#include "config.h"

#if CONFIG_NEARBY
#include <string.h>
#include "nearby.h"
#include "board.h"
#include "aprs/aprs_fmt.h"
#include "position/position.h"

#define CHECK_MS	1000u	// how often a running scan looks at our position

static nearby_list_t lists[2];
static volatile uint8_t serial;		// lists[serial & 1] is the finished one
static uint16_t next;			// the channel the build goes on from, 0 = no build
static int32_t from_lat, from_lon;	// where the list is (being) measured from
static uint32_t checked_ms;

// A located channel into the list being built, in its place by distance
static void insert(uint16_t number, uint32_t rx_hz, int32_t lat, int32_t lon, void *ctx)
{
	nearby_list_t *l = ctx;
	if (!board_in_band(rx_hz, false)) {
		return;
	}
	const uint32_t m = aprs_distance_m(from_lat, from_lon, lat, lon);
	uint8_t at = l->count;
	while (at > 0 && l->meters[at - 1u] > m) {
		at--;
	}
	if (at >= NEARBY_MAX) {
		return;
	}
	if (l->count < NEARBY_MAX) {
		l->count++;
	}
	const uint8_t tail = (uint8_t)(l->count - at - 1u);
	memmove(&l->channel[at + 1u], &l->channel[at], tail * sizeof l->channel[0]);
	memmove(&l->meters[at + 1u], &l->meters[at], tail * sizeof l->meters[0]);
	l->channel[at] = number;
	l->meters[at] = m;
}

static void begin(const position_fix_t *here)
{
	from_lat = here->lat;
	from_lon = here->lon;
	lists[(serial + 1u) & 1u].count = 0;
	next = 1;
}

// One block of channels. The last one finishes the list; an empty one is dropped, so a running scan keeps the old one
static void step(void)
{
	nearby_list_t *l = &lists[(serial + 1u) & 1u];
	next = codeplug_channel_locations(next, insert, l);
	if (next == 0 && l->count != 0) {
		serial++;
	}
}

nearby_start_t nearby_start(uint32_t now_ms)
{
	position_fix_t here;
	if (position_fix(&here, now_ms) == POSITION_SRC_NONE) {
		return NEARBY_NO_POSITION;
	}
	const uint8_t before = serial;
	begin(&here);
	while (next != 0) {
		step();
	}
	checked_ms = now_ms;
	return serial != before ? NEARBY_OK : NEARBY_NO_CHANNELS;
}

void nearby_tick(bool scanning, uint32_t now_ms)
{
	if (!scanning) {
		next = 0;
		return;
	}
	if (next != 0) {
		step();
		return;
	}
	if (now_ms - checked_ms < CHECK_MS) {
		return;
	}
	checked_ms = now_ms;
	position_fix_t here;
	if (position_fix(&here, now_ms) != POSITION_SRC_NONE &&
	    aprs_distance_m(from_lat, from_lon, here.lat, here.lon) >= NEARBY_MOVE_M) {
		begin(&here);
	}
}

const nearby_list_t *nearby_list(void)
{
	return &lists[serial & 1u];
}

uint8_t nearby_serial(void)
{
	return serial;
}

void nearby_name(uint32_t meters, char out[CODEPLUG_NAME_LEN + 1])
{
	uint32_t tenths = meters / 100u;	// of a km
	tenths = tenths > 99999u ? 99999u : tenths;
	char digits[6];
	uint8_t n = 0;
	do {
		digits[n++] = (char)('0' + tenths % 10u);
		tenths /= 10u;
	} while (tenths != 0 || n < 2u);
	char *p = out;
	memcpy(p, "Nearby ", 7);
	p += 7;
	while (n > 1u) {
		*p++ = digits[--n];
	}
	*p++ = '.';
	*p++ = digits[0];
	memcpy(p, "km", 3);
}
#endif
