// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The APRS radar's ranges and geometry (core/ui/radar.h)
#include <stdio.h>
#include "ui/radar.h"

void gfx_pixel(int x, int y, color_t c) { (void)x; (void)y; (void)c; }
void gfx_hline(int x, int y, int w, color_t c) { (void)x; (void)y; (void)w; (void)c; }

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// A station m meters away at deg on a 100 px radar of 10 km, within a pixel of x, y
static bool at(uint32_t m, uint16_t deg, int x, int y)
{
	int gx, gy;
	(void)radar_xy(m, deg, 10000, 100, &gx, &gy);
	return gx >= x - 1 && gx <= x + 1 && gy >= y - 1 && gy <= y + 1;
}

int main(void)
{
	// The smallest range that holds the station, up to the other side of the Earth
	CHECK(radar_ranges[radar_fit(0)] == 200 && radar_ranges[radar_fit(200)] == 200 && radar_ranges[radar_fit(201)] == 500);
	CHECK(radar_ranges[radar_fit(14461)] == 20000 && radar_fit(20037508) == RADAR_RANGES - 1u);
	CHECK(radar_fit(UINT32_MAX) == RADAR_RANGES - 1u && radar_ranges[RADAR_NOTHING] == 10000);
	for (unsigned i = 1; i < RADAR_RANGES; i++) {
		CHECK(radar_ranges[i] > radar_ranges[i - 1]);
	}
	// North up, east right, distance in proportion
	CHECK(at(10000, 0, 0, -100) && at(10000, 90, 100, 0) && at(10000, 180, 0, 100) && at(10000, 270, -100, 0));
	CHECK(at(5000, 90, 50, 0) && at(5000, 45, 35, -35) && at(5000, 225, -35, 35) && at(0, 123, 0, 0));
	CHECK(at(10000, 360, 0, -100));
	// Past the range: on the ring, and said so
	int x, y;
	CHECK(!radar_xy(10000, 90, 10000, 40, &x, &y) && x == 40);
	CHECK(radar_xy(10001, 90, 10000, 40, &x, &y) && x == 40 && y == 0);
	CHECK(radar_xy(UINT32_MAX, 180, 200, 40, &x, &y) && y == 40);
	// Never outside the ring, whatever the direction
	for (unsigned deg = 0; deg < 360; deg++) {
		(void)radar_xy(9999, (uint16_t)deg, 10000, 43, &x, &y);
		CHECK(x * x + y * y <= 45 * 45 && x * x + y * y >= 41 * 41);
	}
	printf("radarTest: %d checks, %s\n", checks, failures ? "FAILED" : "PASSED");
	return failures != 0;
}
