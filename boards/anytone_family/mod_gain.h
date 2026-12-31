// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The DMR modulator's gain from the factory calibration, for the AT-D578UV and the AT-D878UVII Plus: the same words at
// different places in their calibration blocks. Pure
#ifndef ANYTONE_MOD_GAIN_H
#define ANYTONE_MOD_GAIN_H

#include <stdbool.h>
#include <stdint.h>

// --- The DMR modulator's gain by frequency. The VCO's modulation sensitivity changes across a band, so the
// calibration holds a gain word per band and three gain points per band (Q11, 2048 = 1.0): UHF at 400, 460 and 520
// MHz, VHF at 136, 174 and 225 MHz (the last segment also covers 200-300 MHz). Between points the gain is linear in
// whole MHz (the MHz truncated, the result rounded down); below the first point it holds, past the last it goes
// on. The modulator gets word x point / 2048, then x scale / 1000: the calibration's chain puts the outer
// symbols a few percent under 1944 Hz, and scale (per band, measured) brings them to it ---
#define MOD_SCALE_UHF		1033u
#define MOD_SCALE_VHF		1042u

static inline uint16_t mod_gain_at(uint16_t word, const uint16_t g[3], bool uhf, uint32_t hz)
{
	static const uint16_t at[2][3] = { { 136u, 174u, 225u }, { 400u, 460u, 520u } };
	const uint16_t *p = at[uhf];
	int32_t mhz = (int32_t)(hz / 1000000u), v;
	if (mhz <= p[0]) {
		v = g[0];
	} else {
		uint8_t k = mhz < p[1] ? 0u : 1u;
		int32_t num = ((int32_t)g[k + 1u] - g[k]) * (mhz - p[k]), den = p[k + 1u] - p[k];
		v = g[k] + num / den - (num % den < 0 ? 1 : 0);	// floor, also for a falling segment
	}
	if (v <= 0) {
		return 0;
	}
	uint64_t m = (uint64_t)word * (uint32_t)v * (uhf ? MOD_SCALE_UHF : MOD_SCALE_VHF);
	m = (m + 1024000u) / 2048000u;
	return m > 0xFFFFu ? 0xFFFFu : (uint16_t)m;
}

#endif
