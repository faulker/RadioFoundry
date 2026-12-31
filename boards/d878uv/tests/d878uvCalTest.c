// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The AT-D878UVII Plus calibration block parser (cal878.h): a synthetic block (built here, never a radio's) with the
// layout of docs/spec/hardware-anytone.md 4.4, a valid and an invalid marker, and a short read
#include <stdio.h>
#include <string.h>
#include "cal878.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static uint8_t blk[CAL878_HEAD_LEN];
static const uint8_t valid_mark[4] = { 0x55, 0x55, 0xAA, 0xAA };

static void make_block(void)
{
	memset(blk, 0xFF, sizeof(blk));
	for (unsigned t = 0; t < CAL878_LEVELS; t++) {
		for (unsigned i = 0; i < CAL878_UHF_LEN; i++) {
			blk[0x200 + 0x80 * t + i] = (uint8_t)(0x10 * (t + 1) + i % 7);
		}
		for (unsigned i = 0; i < CAL878_VHF_LEN; i++) {
			blk[0x400 + 0x40 * t + i] = (uint8_t)(0x20 * (t + 1) + i % 5);
		}
	}
	// The band points at 0x140 and 0x180: 440.12500 and 155.12500 MHz as 8 BCD digits in 10 Hz units
	static const uint8_t pt[4] = { 0x44, 0x01, 0x25, 0x00 }, vpt[4] = { 0x15, 0x51, 0x25, 0x00 };
	memcpy(&blk[0x140], pt, sizeof(pt));
	memcpy(&blk[0x180], vpt, sizeof(vpt));
}

static void test_valid(void)
{
	cal878_t c;
	make_block();
	CHECK(cal878_parse(blk, sizeof(blk), valid_mark, &c));
	CHECK(c.valid);
	CHECK(c.uhf[0][0] == 0x10 && c.uhf[3][120] == (uint8_t)(0x40 + 120 % 7));
	CHECK(c.vhf[0][0] == 0x20 && c.vhf[3][38] == (uint8_t)(0x80 + 38 % 5));
	CHECK(c.uhf_hz[0] == 440125000u);
}

static void test_wrong_marker(void)
{
	static const uint8_t obsolete[4] = { 0xAA, 0xAA, 0x55, 0x55 };
	static const uint8_t erased[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
	cal878_t c;
	make_block();
	CHECK(cal878_parse(blk, sizeof(blk), obsolete, &c));
	CHECK(!c.valid);
	CHECK(cal878_parse(blk, sizeof(blk), erased, &c));
	CHECK(!c.valid);
}

// The reference trim word at 0x000, 12 bits little-endian (upstream issue #391): the bring-up radio's 02 06 is 1538.
// The top nibble isn't part of it. 0x099 (the speaker gain, 0x0546 on two radios) is not read as a correction
static void test_ref_trim(void)
{
	cal878_t c;
	make_block();
	blk[0x00] = 0x02;
	blk[0x01] = 0x06;
	blk[0x99] = 0x05;
	blk[0x9A] = 0x46;
	CHECK(cal878_parse(blk, sizeof(blk), valid_mark, &c));
	CHECK(c.ref_trim == 0x0602u);
	blk[0x01] = 0xF6;
	CHECK(cal878_parse(blk, sizeof(blk), valid_mark, &c));
	CHECK(c.ref_trim == 0x0602u);
}

// The DMR modulator's gain, with one radio's words. At 433.450 MHz a fixed 0x0C60 (3168) measured 22 % wide of 1944 Hz
// on air (2026-12-26), so about 2583 is right there; the calibration gives 2576
static void test_mod_gain(void)
{
	static const uint8_t uhf[8] = { 0x06, 0x2C, 0x05, 0x51, 0x04, 0xB0, 0x0D, 0xAC };
	static const uint8_t vhf[8] = { 0x12, 0x7B, 0x10, 0x13, 0x0E, 0x46, 0x0D, 0xAC };
	cal878_t c;
	make_block();
	CHECK(cal878_parse(blk, sizeof(blk), valid_mark, &c));
	CHECK(cal878_mod_gain(&c, 433450000u) == 0);	// erased: the default's turn
	memcpy(&blk[0x8A], uhf, sizeof(uhf));
	memcpy(&blk[0xCA], vhf, sizeof(vhf));
	CHECK(cal878_parse(blk, sizeof(blk), valid_mark, &c));
	CHECK(cal878_mod_gain(&c, 433450000u) == 2576u);
	CHECK(cal878_mod_gain(&c, 146550000u) == 8135u);
	blk[0x8C] = blk[0x8D] = 0xFF;
	CHECK(cal878_parse(blk, sizeof(blk), valid_mark, &c));
	CHECK(cal878_mod_gain(&c, 433450000u) == 0 && cal878_mod_gain(&c, 146550000u) != 0);
	c.valid = false;
	CHECK(cal878_mod_gain(&c, 146550000u) == 0 && cal878_mod_gain(NULL, 146550000u) == 0);
}

// The A/B pair: the written copy that isn't superseded is the current one
static void test_current(void)
{
	static const uint8_t cur[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0x55, 0x55, 0xAA, 0xAA };
	static const uint8_t old[8] = { 0xAA, 0xAA, 0x55, 0x55, 0x55, 0x55, 0xAA, 0xAA };
	static const uint8_t old_last[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xAA, 0xAA, 0x55, 0x55 };
	static const uint8_t blank[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	CHECK(cal878_current(cur));
	CHECK(!cal878_current(old));
	CHECK(!cal878_current(old_last));
	CHECK(!cal878_current(blank));
}

static void test_short(void)
{
	cal878_t c;
	make_block();
	CHECK(!cal878_parse(blk, CAL878_HEAD_LEN - 1, valid_mark, &c));
	CHECK(!c.valid);
}

int main(void)
{
	test_valid();
	test_wrong_marker();
	test_short();
	test_current();
	test_ref_trim();
	test_mod_gain();
	if (failures) {
		printf("d878uvCalTest: %d failures\n", failures);
		return 1;
	}
	printf("d878uvCalTest: passed\n");
	return 0;
}
