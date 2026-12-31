// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The Mic gain setting (mic878.h): the middle step is the board's own level, each step up is never quieter, the ends hold
#include <stdio.h>
#include "mic878.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
	CHECK(mic878_agc_max(0) == 0x20 && mic878_fm_41(0) == D878UV_FM_TX_41);
	CHECK(mic878_agc_max(10) == 0x34 && mic878_agc_max(-10) == 0x0C);	// 26 dB and 6 dB
	CHECK(mic878_agc_max(127) == mic878_agc_max(10) && mic878_agc_max(-128) == mic878_agc_max(-10));
	CHECK(mic878_fm_41(10) == 0x4710 && mic878_fm_41(-10) == 0x4702);
	CHECK(mic878_fm_41(127) == mic878_fm_41(10) && mic878_fm_41(-128) == mic878_fm_41(-10));
	for (int db = -10; db < 10; db += 2) {
		CHECK(mic878_agc_max((int8_t)(db + 2)) == mic878_agc_max((int8_t)db) + 4);
		CHECK(mic878_fm_41((int8_t)(db + 2)) >= mic878_fm_41((int8_t)db));
		CHECK((mic878_fm_41((int8_t)db) & 0xFF80u) == (D878UV_FM_TX_41 & 0xFF80u));
	}
	printf("d878uvMicTest: %s\n", fails ? "FAILED" : "all passed");
	return fails != 0;
}
