// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The bandscope's sweep (bandscope.h)
#include "config.h"

#if CONFIG_BANDSCOPE
#include "bandscope.h"

bandscope_t bandscope;

#define PEAK_OVER	6	// dB over the bar's first point that make a signal, not noise

uint32_t bandscope_width(uint32_t hz)
{
	if (hz <= 5000u) {
		return 5000u;
	}
	if (hz <= 12500u) {
		return 12500u;
	}
	if (hz >= BANDSCOPE_WIDTH_MAX) {
		return BANDSCOPE_WIDTH_MAX;
	}
	return (hz + BANDSCOPE_POINT_HZ - 1u) / BANDSCOPE_POINT_HZ * BANDSCOPE_POINT_HZ;
}

uint8_t bandscope_points(uint32_t width_hz)
{
	return width_hz <= BANDSCOPE_POINT_HZ ? 1u : (uint8_t)(width_hz / BANDSCOPE_POINT_HZ);
}

uint32_t bandscope_hz(uint8_t bin, uint8_t point)
{
	const uint32_t width = bandscope.width_hz;
	return bandscope.center_hz + bin * width - BANDSCOPE_BINS / 2u * width +
	       point * (width / bandscope_points(width));
}

void bandscope_begin(uint32_t center_hz, uint32_t width_hz, uint32_t now_ms)
{
	bandscope.center_hz = center_hz;
	bandscope.width_hz = bandscope_width(width_hz);
	for (uint8_t i = 0; i < BANDSCOPE_BINS; i++) {
		bandscope.level[i] = 0;
		bandscope.peak[i] = 0;
	}
	bandscope.bin = 0;
	bandscope.point = bandscope.best = bandscope.best_point = 0;
	bandscope.sweeps = bandscope.sweep_ms = 0;
	bandscope.begun_ms = now_ms;
}

void bandscope_put(int dbm, uint32_t now_ms)
{
	int level = dbm - BANDSCOPE_LEVEL_0;
	level = level < 0 ? 0 : level > UINT8_MAX ? UINT8_MAX : level;
	if (bandscope.point == 0) {
		bandscope.first = (uint8_t)level;
	}
	if (level > bandscope.best) {
		bandscope.best = (uint8_t)level;
		bandscope.best_point = level >= bandscope.first + PEAK_OVER ? bandscope.point : 0;
	}
	if (++bandscope.point < bandscope_points(bandscope.width_hz)) {
		return;
	}
	const uint8_t bin = bandscope.bin;
	bandscope.level[bin] = bandscope.best;
	bandscope.peak[bin] = bandscope.best_point;
	bandscope.point = bandscope.best = bandscope.best_point = 0;
	if (bin + 1u < BANDSCOPE_BINS) {
		bandscope.bin = (uint8_t)(bin + 1u);
		return;
	}
	bandscope.bin = 0;
	bandscope.sweeps++;
	bandscope.sweep_ms = now_ms - bandscope.begun_ms;
	bandscope.begun_ms = now_ms;
}
#endif
