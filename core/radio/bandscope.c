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

// The level of the noise: the middle one of the bars read
static uint8_t noise_level(void)
{
	uint8_t read = 0;
	for (uint8_t i = 0; i < BANDSCOPE_BINS; i++) {
		read += bandscope.level[i] != 0;
	}
	for (uint8_t i = 0; i < BANDSCOPE_BINS; i++) {
		const uint8_t level = bandscope.level[i];
		uint8_t below = 0, same = 0;
		for (uint8_t k = 0; k < BANDSCOPE_BINS && level != 0; k++) {
			below += bandscope.level[k] != 0 && bandscope.level[k] < level;
			same += bandscope.level[k] == level;
		}
		if (below <= read / 2u && read / 2u < below + same) {
			return level;
		}
	}
	return UINT8_MAX;	// nothing read: nothing is loud
}

void bandscope_loud_add(bandscope_loud_list_t *l)
{
	const uint32_t over = noise_level() + BANDSCOPE_LOUD_OVER;
	for (uint8_t i = 0; i < l->count; i++) {
		l->row[i].now = false;
	}
	for (uint8_t i = 0; i < BANDSCOPE_BINS; i++) {
		const uint8_t level = bandscope.level[i];
		if (level < over || (i > 0 && bandscope.level[i - 1u] >= level) ||
		    (i + 1u < BANDSCOPE_BINS && bandscope.level[i + 1u] > level)) {
			continue;
		}
		const uint32_t hz = bandscope_hz(i, bandscope.peak[i]);
		// The row this signal has: the nearest less than a bar away, as its level can move it to the bar beside
		uint8_t at = l->count;
		uint32_t near = bandscope.width_hz;
		for (uint8_t k = 0; k < l->count; k++) {
			const uint32_t away = l->row[k].hz > hz ? l->row[k].hz - hz : hz - l->row[k].hz;
			if (!l->row[k].now && away < near) {
				near = away;
				at = k;
			}
		}
		if (at == l->count) {
			if (l->count == BANDSCOPE_LOUD_MAX) {
				at = BANDSCOPE_LOUD_MAX - 1u;	// the weakest: the rows are in order
				if (l->row[at].level >= level) {
					continue;
				}
			} else {
				l->count++;
			}
			l->row[at] = (bandscope_loud_t){ .hz = hz, .level = level };
		}
		l->row[at].now = true;
		if (level >= l->row[at].level) {
			l->row[at].level = level;
			l->row[at].hz = hz;
		}
		for (; at > 0 && l->row[at].level > l->row[at - 1u].level; at--) {
			const bandscope_loud_t row = l->row[at];
			l->row[at] = l->row[at - 1u];
			l->row[at - 1u] = row;
		}
	}
}
#endif
