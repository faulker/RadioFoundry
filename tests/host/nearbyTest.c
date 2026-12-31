// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The nearby scan's list (core/radio/nearby.c): nearest first, the farthest dropped, built again after a move
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "radio/nearby.h"
#include "position/position.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static const band_t bands[] = { { .lo_hz = 400000000, .hi_hz = 480000000, .tx = true } };
const board_t board = { .bands = bands, .band_count = 1 };

// Channels 1..chans, one a block. Channel n is n x 0.01 degree (1.11 km) north of the start, in a shuffled order
static uint16_t chans, blocks;
static bool off_band;
static int32_t place(uint16_t n) { return 400000000 + (int32_t)((n * 7u) % chans + 1u) * 100000; }
uint16_t codeplug_channel_locations(uint16_t first, codeplug_location_fn fn, void *ctx)
{
	blocks++;
	if (chans == 0) {
		return 0;
	}
	fn(first, off_band ? 146000000 : 446000000, place(first), -1050000000, ctx);
	return first < chans ? (uint16_t)(first + 1u) : 0;
}

static uint8_t src;
static position_fix_t here = { .lat = 400000000, .lon = -1050000000 };
uint8_t position_fix(position_fix_t *out, uint32_t now_ms)
{
	(void)now_ms;
	*out = here;
	return src;
}

static bool sorted(void)
{
	const nearby_list_t *l = nearby_list();
	for (uint8_t i = 1; i < l->count; i++) {
		if (l->meters[i] < l->meters[i - 1u]) {
			return false;
		}
	}
	return true;
}

int main(void)
{
	chans = 40;
	CHECK(nearby_start(0) == NEARBY_NO_POSITION);
	src = POSITION_SRC_GPS;
	chans = 0;
	CHECK(nearby_start(0) == NEARBY_NO_CHANNELS);
	chans = 40;
	off_band = true;
	CHECK(nearby_start(0) == NEARBY_NO_CHANNELS);
	off_band = false;

	CHECK(nearby_start(0) == NEARBY_OK);
	const nearby_list_t *l = nearby_list();
	CHECK(l->count == NEARBY_MAX && sorted());
	CHECK(l->channel[0] == 40 && l->meters[0] > 1100 && l->meters[0] < 1125);	// 40 x 7 % 40 = 0: the nearest
	CHECK(l->meters[NEARBY_MAX - 1u] > 17700 && l->meters[NEARBY_MAX - 1u] < 17900);	// the 16th

	// Standing still, or not scanning: nothing is read
	uint8_t was = nearby_serial();
	blocks = 0;
	nearby_tick(true, 5000);
	here.lat += 50000;		// 550 m
	nearby_tick(true, 10000);
	CHECK(blocks == 0);
	// Past 1 km: a block a tick, and the radio's list stays whole until the new one is done
	here.lat = 400000000 + 41 * 100000;	// north of them all
	nearby_tick(false, 15000);
	nearby_tick(true, 20000);
	CHECK(blocks == 0);
	for (uint16_t i = 0; i < 39; i++) {
		nearby_tick(true, 20010);
		CHECK(nearby_serial() == was && nearby_list()->channel[0] == 40);
	}
	nearby_tick(true, 20010);
	CHECK(blocks == 40 && nearby_serial() == (uint8_t)(was + 1u) && sorted());
	CHECK(place(nearby_list()->channel[0]) == 400000000 + 40 * 100000);
	// A build that finds nothing keeps the list there is
	was = nearby_serial();
	off_band = true;
	here.lat += 200000;
	for (uint16_t i = 0; i < 60; i++) {
		nearby_tick(true, 30000);
	}
	CHECK(nearby_serial() == was && nearby_list()->count == NEARBY_MAX);
	// The fix lost: the same
	src = POSITION_SRC_NONE;
	blocks = 0;
	nearby_tick(true, 60000);
	nearby_tick(true, 60010);
	CHECK(blocks == 0 && nearby_list()->count == NEARBY_MAX);

	char name[CODEPLUG_NAME_LEN + 1];
	nearby_name(0, name);
	CHECK(strcmp(name, "Nearby 0.0km") == 0);
	nearby_name(12345, name);
	CHECK(strcmp(name, "Nearby 12.3km") == 0);
	nearby_name(20000000, name);
	CHECK(strcmp(name, "Nearby 9999.9km") == 0);
	printf("nearby: %d checks, %d failures\n", checks, failures);
	return failures != 0;
}
