// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus battery: the 2S pack behind a divider on PC1 (ADC channel 11, the pin in analog mode). The divider is
// taken as 1:4 on the 3.3 V reference: 1856 counts (6.0 V) just after the radio switched itself off flat, 2495 (8.0 V) on
// a charged pack (docs/testing/d878uv-bringup.md). Not checked with a voltmeter yet. Pure: power_d878uv.c applies it,
// d878uvBatteryTest checks it
#ifndef D878UV_BATTERY_SCALE_H
#define D878UV_BATTERY_SCALE_H

#include <stdint.h>

#define BAT_ADC_CH		11u	// PC1
#define BAT_FULL_SCALE_MV	13200u	// 4 x 3.3 V, at 4096 counts
#define BAT_FULL_MV		8200u
#define BAT_EMPTY_MV		6400u	// 0 %, before the radio switches itself off at about 6.0 V
#define BAT_LOW_MV		6600u	// the low battery beep, about 10 %

// The pack's voltage in mV from a reading of BAT_ADC_CH
static inline uint32_t battery_scale_mv(uint16_t raw)
{
	return (uint32_t)raw * BAT_FULL_SCALE_MV / 4096u;
}

#endif
