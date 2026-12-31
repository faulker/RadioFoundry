// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The bandscope's sweep (core/radio/bandscope.c): the frequencies it reads, the level of each bar, the sweep's end
#include <stdio.h>
#include "radio/bandscope.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void)
{
	// Every zoom: the middle bar starts on the center, points climb evenly and never more than 25 kHz apart
	static const uint32_t widths[] = { 5000, 12500, 25000, 50000, 100000, 1000000 };
	for (uint8_t z = 0; z < sizeof widths / sizeof widths[0]; z++) {
		bandscope_begin(431150000, widths[z], 1000);
		CHECK(bandscope.width_hz == widths[z] && bandscope_hz(BANDSCOPE_BINS / 2u, 0) == 431150000);
		uint32_t last = 0, reads = 0;
		while (bandscope.sweeps == 0 && reads < 5000) {
			const uint32_t hz = bandscope_hz(bandscope.bin, bandscope.point);
			CHECK(last == 0 || (hz > last && hz - last <= 25000));
			last = hz;
			reads++;
			bandscope_put(hz == 431150000 ? -60 : -120, 1000 + reads * 20);
		}
		CHECK(reads == BANDSCOPE_BINS * bandscope_points(widths[z]) && bandscope.sweep_ms == reads * 20);
		CHECK(bandscope.bin == 0 && bandscope.level[BANDSCOPE_BINS / 2u] == 90 && bandscope.level[0] == 30);
	}
	// A wide bar keeps its strongest point and where it was
	bandscope_begin(431150000, 100000, 0);
	bandscope_put(-120, 0);
	bandscope_put(-110, 0);
	bandscope_put(-70, 0);
	CHECK(bandscope.level[0] == 0);		// not until the bar is done
	bandscope_put(-115, 0);
	CHECK(bandscope.level[0] == 80 && bandscope.peak[0] == 2 && bandscope.bin == 1);
	// Noise: the strongest level, but the bar's own frequency
	bandscope_put(-120, 0);
	bandscope_put(-117, 0);
	bandscope_put(-116, 0);
	bandscope_put(-119, 0);
	CHECK(bandscope.level[1] == 34 && bandscope.peak[1] == 0);
	// No reading and readings off the scale
	bandscope_begin(431150000, 5000, 0);
	CHECK(bandscope.level[0] == 0 && bandscope.peak[0] == 0);	// the old bars are gone
	bandscope_put(-200, 0);
	bandscope_put(200, 0);
	CHECK(bandscope.level[0] == 0 && bandscope.level[1] == 255);
	// A typed range's width goes up to one that keeps channel steps
	CHECK(bandscope_width(1) == 5000 && bandscope_width(5001) == 12500 && bandscope_width(12501) == 25000);
	CHECK(bandscope_width(125000) == 125000 && bandscope_width(125001) == 150000);
	CHECK(bandscope_width(4000000000u) == BANDSCOPE_WIDTH_MAX && bandscope_points(BANDSCOPE_WIDTH_MAX) == 255);
	printf("bandscope: %d checks, %d failures\n", checks, failures);
	return failures != 0;
}
