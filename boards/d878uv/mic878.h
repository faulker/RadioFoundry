// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus: the Mic gain setting (hal_radio_t.mic_gain, -10..+10 dB from the board's own level) on the two
// microphone paths. DMR takes the microphone from the codec, whose AGC (TLV320AIC3204 page 0 registers 0x56 and 0x58)
// raises speech toward its target by at most the gain in 0x58, half a dB a step: 16 dB as the baseband's set-up has it,
// which left one owner's voice quiet at another radio (2026-12-27). FM takes it from the AT1846S, whose transmit voice
// gain is 0x41 bits 6:0. Its scale isn't documented; taken as linear, to be measured on air. Pure
#ifndef D878UV_MIC878_H
#define D878UV_MIC878_H

#include <stdint.h>
#include "rf_fm_tx.h"

#define MIC878_AGC_MAX		0x20u	// 0x58 at 0 dB: 16 dB

// The AGC's highest gain (register 0x58) for the setting
static inline uint8_t mic878_agc_max(int8_t db)
{
	int g = (int)MIC878_AGC_MAX + 2 * (db < -10 ? -10 : db > 10 ? 10 : db);
	return (uint8_t)g;
}

// The AT1846S's 0x41 for the setting: D878UV_FM_TX_41's voice gain times 10^(db/20), to the nearest step, never 0
static inline uint16_t mic878_fm_41(int8_t db)
{
	static const uint8_t gain[11] = { 2, 2, 3, 3, 4, 5, 6, 8, 10, 13, 16 };	// -10 to +10 dB in 2 dB steps
	int i = ((db < -10 ? -10 : db > 10 ? 10 : db) + 10) / 2;
	return (uint16_t)((D878UV_FM_TX_41 & ~0x7Fu) | gain[i]);
}

#endif
