// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The two volume controls the knob drives (volume.h); the knob's own curve is the core's (volumePotTest)
#include <stdio.h>
#include "volume.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

int main(void)
{
	// DMR: HPL alone, 0 mutes; 1..100 is -6 dB up to the factory +20 dB, the DAC at its default
	CHECK(vol_codec(0, true).hpl == 0x3A && vol_codec(0, true).dac == 0x81);	// both at their lowest
	CHECK(vol_codec(1, true).hpl == 0x3A);		// -6 dB, six bits two's complement
	CHECK(vol_codec(100, true).hpl == 0x14);	// +20 dB: the factory's level
	CHECK(vol_codec(50, true).hpl == 7);		// +7 dB
	// FM: 0 as in DMR; 1..100 is -46 dB (HPL -6, the DAC -40) up to 0 dB
	CHECK(vol_codec(0, false).hpl == 0x3A && vol_codec(0, false).dac == 0x81);
	CHECK(vol_codec(1, false).hpl == 0x3A && vol_codec(1, false).dac == 0xB0);
	CHECK(vol_codec(100, false).hpl == 0 && vol_codec(100, false).dac == 0);
	// Every position: DMR leaves the DAC alone, FM never passes 0 dB nor gets quieter as the knob goes up
	int last = -100;
	for (int p = 1; p <= 100; p++) {
		CHECK(vol_codec((uint8_t)p, true).dac == 0);
		vol_codec_t v = vol_codec((uint8_t)p, false);
		int half = 2 * (v.hpl >= 0x20 ? (int)v.hpl - 0x40 : (int)v.hpl) + (int8_t)v.dac;
		CHECK(half <= 0 && half >= last && (last == -100 || half - last <= 2));
		last = half;
	}
	// The AT1846S's output into the codec (0x44 bits 3:0), whatever the knob: full in DMR (the baseband decodes it;
	// lower starved the decoder), half in FM (full overloaded the baseband's analog path)
	CHECK(vol_rf_level(true) == 15);
	CHECK(vol_rf_level(false) == 8);
	if (failures) {
		printf("d878uvVolumeTest: %d failures\n", failures);
		return 1;
	}
	printf("d878uvVolumeTest: passed\n");
	return 0;
}
