// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus volume: the knob is a pot on PC2 (ADC channel 12, the pin in analog mode), turned into a position
// by the core's curve (measured, docs/testing/d878uv-bringup.md session 46). In both modes the voice comes from the
// codec's HPL output. Pure: power_d878uv.c and radio_d878uv.c apply it, d878uvVolumeTest checks it
#ifndef D878UV_VOLUME_H
#define D878UV_VOLUME_H

#include <stdbool.h>
#include <stdint.h>

#define VOL_ADC_CH		12u	// PC2
// The knob's readings for the core's curve (core/radio/volume_pot.h): bottom, mid-rotation and top, measured on one radio
// with the pin in analog mode. The first quarter turn reads 0-2: silent
#define VOL_POT_CAL		{ .min = 0, .mid = 2657, .max = 4095, .mute = 3 }

// The knob's level on the codec (TLV320AIC3204): the headphone driver's gain (HPL, page 1 register 0x10: bits
// 5:0 the gain in dB, two's complement) and the left DAC's digital volume (page 0 register 0x41: half dB steps, two's
// complement, 0 the chip's default)
typedef struct {
	uint8_t hpl, dac;
} vol_codec_t;

#define VOL_HPL_MIN	(-6)
#define VOL_DAC_MIN	0x81u	// -63.5 dB, the lowest

// percent 0 is the DAC and HPL at their lowest: HPL's mute bit with the DAC at its default let FM and DMR through (heard
// on a radio). DMR: 1..100 is HPL -6 dB to +20 dB, the factory's level (the baseband's set-up writes 0x14), the DAC at
// its default. FM comes out of the baseband much louder: over DMR's range the speaker amplifier was overdriven at every
// position and the knob changed nothing (heard on a radio), and with the DAC 20 dB down the knob worked. So FM is -46 dB
// to 0 dB: HPL down to its -6 dB, the DAC below that. A 12.5 kHz channel carries half the deviation of a 25 kHz one, so
// half the audio: narrow FM is VOL_NARROW_DB higher at every position, the two then equally loud. narrow is ignored in DMR
#define VOL_NARROW_DB	6

// A Bluetooth headset hears HPL too, and quietly (heard on a radio, 2027-01-01): with the radio's own speaker off, which
// that level would overdrive, every position is VOL_BT_DB higher
#define VOL_BT_DB	9

static inline vol_codec_t vol_codec(uint8_t percent, bool dmr, bool narrow, bool headset)
{
	vol_codec_t v = { VOL_HPL_MIN & 0x3F, VOL_DAC_MIN };
	if (percent == 0u) {
		return v;
	}
	const int32_t range = dmr ? 26 : 46, top = (dmr ? 20 : narrow ? VOL_NARROW_DB : 0) + (headset ? VOL_BT_DB : 0);
	int32_t db = top - range + ((int32_t)(percent > 100u ? 99u : percent - 1u) * range + 49) / 99;
	int32_t hpl = db < VOL_HPL_MIN ? VOL_HPL_MIN : db;
	v.hpl = (uint8_t)(hpl & 0x3F);
	v.dac = (uint8_t)((db - hpl) * 2);
	return v;
}

// The AT1846S's output into the codec (register 0x44 bits 3:0, 0..15), which the knob doesn't set: all received audio
// goes through the baseband and out of the codec's HPL, where the knob is. Full in DMR (the baseband decodes it; turned
// down it starved the decoder), half in FM (full overloaded the baseband's analog path), measured in sessions 46-47
static inline uint8_t vol_rf_level(bool dmr)
{
	return dmr ? 15u : 8u;
}

#endif
