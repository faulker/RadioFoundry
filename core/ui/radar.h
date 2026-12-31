// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The APRS radar's ranges and geometry (ui_radar.c). Pure: radarTest checks them
#ifndef RADAR_H
#define RADAR_H

#include <stdint.h>
#include <stdbool.h>
#include "plot.h"

// The outer ring's distances in meters, nearest first
static const uint32_t radar_ranges[] = { 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000,
					 2000000, 5000000, 10000000, 20037600 };
#define RADAR_RANGES	((uint8_t)(sizeof radar_ranges / sizeof radar_ranges[0]))
#define RADAR_NOTHING	5u	// the range with no station to fit: 10 km

// The smallest range that holds a station m meters away
static inline uint8_t radar_fit(uint32_t m)
{
	uint8_t i = 0;
	while (i < RADAR_RANGES - 1u && radar_ranges[i] < m) {
		i++;
	}
	return i;
}

// Where a station m meters away at deg goes, from the center, on a radar of radius r pixels showing range meters. True
// when it is past the range: then it sits on the ring
static inline bool radar_xy(uint32_t m, uint16_t deg, uint32_t range, int r, int *x, int *y)
{
	const bool past = m > range;
	const int d = past ? r : (int)(((uint64_t)m * (uint32_t)r + range / 2u) / range);
	const int s = d * plot_sin(deg), c = d * plot_sin(deg + 90);
	*x = (s + (s < 0 ? -128 : 128)) / 256;
	*y = -((c + (c < 0 ? -128 : 128)) / 256);
	return past;
}

#endif
