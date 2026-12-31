// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus: the brightness setting as the backlight timer's compare value (display_d878uv.c). Pure:
// d878uvBacklightTest checks it. The light needs some on-time each period before it glows, and that differs between radios of
// this model: about 65 us (1013 counts) in docs/testing/backlight-curve.md, but on another one 1565 counts (104 us) were
// black and 1834 (122 us) lit. The curve starts above the later one
#ifndef D878UV_BACKLIGHT_H
#define D878UV_BACKLIGHT_H

#include <stdint.h>

#define BL_PRESCALER	7u		// 120 MHz / 8 / 4096 = 3662 Hz: above the 3 kHz the guide sets against flicker
#define BL_FULL		4096u		// counts a period; a compare value of all of them holds the light on
#define BL_LIT		1834u		// seen lit on the radio that needs more
#define BL_FLOOR	1950u		// 1 %

// 0 is off, 1 the floor, 100 and above fully on, with a square curve between
static inline uint16_t bl_raw(uint8_t percent)
{
	if (percent == 0u) {
		return 0;
	}
	const uint32_t p = percent >= 100u ? 99u : percent - 1u;
	return (uint16_t)(BL_FLOOR + (BL_FULL - BL_FLOOR) * p * p / (99u * 99u));
}

#endif
