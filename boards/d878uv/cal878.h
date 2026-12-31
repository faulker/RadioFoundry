// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus factory calibration: the block at NAND 0x02F60000 (docs/spec/hardware-anytone.md 4.4, measured on a
// radio). Read only, never written. Pure: the board reads the bytes, d878uvCalTest checks the parse. The tables' roles
// (one per TX power level) are inferred; the parser only places them
#ifndef D878UV_CAL878_H
#define D878UV_CAL878_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "../anytone_family/mod_gain.h"

#define CAL878_ADDR_A		0x02F60000u	// the block pair's NAND byte addresses (upstream issue #391)
#define CAL878_ADDR_B		0x02F80000u
#define CAL878_MARKS_OFFSET	0x1FFF8u	// the block's last two words (cal878_current)
#define CAL878_HEAD_LEN		0x600u		// the bytes read from the block's start (the tables end at 0x5CA)
#define CAL878_LEVELS		4u
#define CAL878_MOD_UHF		0x080u		// the DMR modulator's gain, a block per band (VHF: 0x0C0): three points
#define CAL878_MOD_PTS		0x00Au		// and the word they scale, big-endian (mod_gain.h; the AT-D578UV's layout
#define CAL878_MOD_WORD		0x010u		// 0x40 lower, checked by one radio's measured deviation)
#define CAL878_UHF_LEN		121u		// one byte per MHz, 400-520 MHz (I)
#define CAL878_VHF_LEN		39u		// one byte per MHz, 136-174 MHz (I)

typedef struct {
	bool valid;
	uint8_t uhf[CAL878_LEVELS][CAL878_UHF_LEN];
	uint8_t vhf[CAL878_LEVELS][CAL878_VHF_LEN];
	uint32_t uhf_hz[3], vhf_hz[3];	// the band points at 0x140 and 0x180 (I: edges and mid-band)
	uint16_t ref_trim;		// 0x000, 12 bits little-endian: the reference frequency trim (upstream issue #391).
					// Kept, not applied: the DAC output that carries it is not identified on this board
	uint16_t mod_word[2], mod_pts[2][3];	// the DMR modulator's gain, VHF then UHF
} cal878_t;

#define CAL878_REF_TRIM_MASK	0x0FFFu

// The pair's current copy, from its last two words: the last one 55 55 AA AA (written), and neither AA AA 55 55
// (superseded)
static inline bool cal878_current(const uint8_t m[8])
{
	static const uint8_t written[4] = { 0x55, 0x55, 0xAA, 0xAA }, old[4] = { 0xAA, 0xAA, 0x55, 0x55 };
	return memcmp(&m[4], written, 4) == 0 && memcmp(m, old, 4) != 0;
}

// 8 BCD digits, most significant first, in 10 Hz units; 0 if a digit isn't decimal
static inline uint32_t cal878_bcd_hz(const uint8_t *b)
{
	uint32_t v = 0;
	for (unsigned i = 0; i < 4u; i++) {
		uint8_t hi = b[i] >> 4, lo = b[i] & 0x0Fu;
		if (hi > 9u || lo > 9u) {
			return 0;
		}
		v = v * 100u + hi * 10u + lo;
	}
	return v * 10u;
}

// head: the block's first len bytes; mark: its last word. False if len is short. out->valid only with the valid mark
static inline bool cal878_parse(const uint8_t *head, uint32_t len, const uint8_t mark[4], cal878_t *out)
{
	static const uint8_t valid_mark[4] = { 0x55, 0x55, 0xAA, 0xAA };
	memset(out, 0, sizeof(*out));
	if (len < CAL878_HEAD_LEN) {
		return false;
	}
	for (unsigned t = 0; t < CAL878_LEVELS; t++) {
		memcpy(out->uhf[t], &head[0x200u + 0x80u * t], CAL878_UHF_LEN);
		memcpy(out->vhf[t], &head[0x400u + 0x40u * t], CAL878_VHF_LEN);
	}
	for (unsigned i = 0; i < 3u; i++) {
		out->uhf_hz[i] = cal878_bcd_hz(&head[0x140u + 4u * i]);
		out->vhf_hz[i] = cal878_bcd_hz(&head[0x180u + 4u * i]);
	}
	out->ref_trim = (uint16_t)((head[0x00u] | head[0x01u] << 8) & CAL878_REF_TRIM_MASK);
	for (unsigned b = 0; b < 2u; b++) {
		const uint8_t *m = &head[b ? CAL878_MOD_UHF : CAL878_MOD_UHF + 0x40u];
		out->mod_word[b] = (uint16_t)(m[CAL878_MOD_WORD] << 8 | m[CAL878_MOD_WORD + 1u]);
		for (unsigned i = 0; i < 3u; i++) {
			out->mod_pts[b][i] = (uint16_t)(m[CAL878_MOD_PTS + 2u * i] << 8 | m[CAL878_MOD_PTS + 2u * i + 1u]);
		}
	}
	out->valid = memcmp(mark, valid_mark, sizeof(valid_mark)) == 0;
	return true;
}

// The DMR modulator's gain at hz; 0 when the block is missing or invalid, or a word is zero or erased: the caller has a
// default
static inline uint16_t cal878_mod_gain(const cal878_t *c, uint32_t hz)
{
	bool uhf = hz >= 300000000u;
	if (c == NULL || !c->valid || c->mod_word[uhf] == 0u || c->mod_word[uhf] == 0xFFFFu) {
		return 0;
	}
	for (unsigned i = 0; i < 3u; i++) {
		if (c->mod_pts[uhf][i] == 0u || c->mod_pts[uhf][i] == 0xFFFFu) {
			return 0;
		}
	}
	return mod_gain_at(c->mod_word[uhf], c->mod_pts[uhf], uhf, hz);
}

// PA4's DAC for a transmit power level (0 Low .. 3 Turbo) at hz: the level's table byte at hz's MHz, << 4 (the DAC is
// 12 bits, the table 8; the scaling the family's other board uses, and the Low level at 433 MHz, 0x3C << 4 = 960, is
// where the PA's output measured as expected, transmit session 52). UHF 400-520 MHz, VHF 136-174 MHz; 0 when the block
// is missing or invalid, the level unknown or hz outside both tables: the caller doesn't transmit then
static inline uint16_t cal878_dac(const cal878_t *c, uint32_t hz, uint8_t level)
{
	if (c == NULL || !c->valid || level >= CAL878_LEVELS) {
		return 0;
	}
	const uint8_t *t[CAL878_LEVELS];
	unsigned i;
	if (hz >= 400000000u && hz < 400000000u + CAL878_UHF_LEN * 1000000u) {
		i = (hz - 400000000u) / 1000000u;
		for (unsigned l = 0; l < CAL878_LEVELS; l++) {
			t[l] = c->uhf[l];
		}
	} else if (hz >= 136000000u && hz < 136000000u + CAL878_VHF_LEN * 1000000u) {
		i = (hz - 136000000u) / 1000000u;
		for (unsigned l = 0; l < CAL878_LEVELS; l++) {
			t[l] = c->vhf[l];
		}
	} else {
		return 0;
	}
	// The levels must rise (or stay) at this entry: the block is read without ECC, so a flipped byte would otherwise
	// key at a wrong drive (0xFF << 4 at Low). Out of order: no level here
	for (unsigned l = 1; l < CAL878_LEVELS; l++) {
		if (t[l][i] < t[l - 1u][i]) {
			return 0;
		}
	}
	// 0xFF is erased flash, not a level: one radio's second copy carries the valid mark with every table erased, and
	// would key each level at the DAC's top
	if (t[CAL878_LEVELS - 1u][i] == 0xFFu) {
		return 0;
	}
	return (uint16_t)(t[level][i] << 4);
}

#endif
