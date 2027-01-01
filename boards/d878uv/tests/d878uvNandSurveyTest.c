// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// A NAND block's summary (nand_survey.h) over small blocks made here: blank, the factory's block mark, a marker at the
// end only, data in the middle
#include <stdio.h>
#include <string.h>
#include "nand_survey.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

#define PAGE	256u
#define SIZE	(PAGE * 8u)
static uint8_t blk[SIZE];

static nand_survey_t sum(bool bad)
{
	nand_survey_t s;
	nand_survey_begin(&s, bad);
	for (uint32_t at = 0; at < SIZE; at += 64u) {
		nand_survey_add(&s, at, blk + at, 64u, PAGE, SIZE);
	}
	return s;
}

int main(void)
{
	memset(blk, 0xFF, sizeof(blk));
	nand_survey_t s = sum(false);
	CHECK(s.bytes == 0 && s.pages == 0 && s.first == NAND_SURVEY_NONE && s.last == NAND_SURVEY_NONE && !s.bad);
	const uint32_t blank = s.hash;

	memset(blk, 0x55, 10);		// the factory's mark
	s = sum(false);
	CHECK(s.bytes == 10 && s.pages == 1 && s.first == 0 && s.last == 0);
	CHECK(s.head[0] == 0x55 && s.head[7] == 0x55 && s.hash != blank);

	memset(blk, 0xFF, sizeof(blk));
	memcpy(&blk[SIZE - 4], "\x55\x55\xAA\xAA", 4);	// the stock pair marker
	s = sum(true);
	CHECK(s.bytes == 4 && s.pages == 1 && s.first == 7 && s.last == 7 && s.bad);
	CHECK(memcmp(s.tail, "\xFF\xFF\xFF\xFF\x55\x55\xAA\xAA", 8) == 0);

	memset(blk, 0xFF, sizeof(blk));
	blk[2 * PAGE + 200] = 0;	// late in a page, and in two pages running
	blk[3 * PAGE] = 1;
	blk[5 * PAGE + 70] = 2;
	s = sum(false);
	CHECK(s.bytes == 3 && s.pages == 3 && s.first == 2 && s.last == 5);

	s.ecc_failed = 9;
	uint8_t out[NAND_SURVEY_LEN];
	nand_survey_put(&s, out);
	CHECK(out[0] == 0 && out[1] == 3 && out[2] == 2 && out[3] == 5 && out[4] == 9 && out[8] == 3 && out[9] == 0);
	CHECK(out[12] == (uint8_t)s.hash && out[15] == (uint8_t)(s.hash >> 24) && out[16] == 0xFF && out[31] == 0xFF);

	// Write-only keys: raw reads stop at RadioFoundry's storage, also one that starts under it or wraps past the top
	const uint32_t own = 1792u * 64u * 2048u;
	CHECK(nand_survey_readable(0x02F60000u, 32, own) && nand_survey_readable(own - 32u, 32, own));	// the calibration
	CHECK(!nand_survey_readable(own - 31u, 32, own) && !nand_survey_readable(own, 1, own));
	CHECK(!nand_survey_readable(0x0FFFFFFFu, 1, own) && !nand_survey_readable(0xFFFFFFF0u, 32, own));
	nand_survey_hide(&s);
	nand_survey_put(&s, out);
	CHECK(out[1] == 3 && out[8] == 3 && out[12] == 0 && out[15] == 0);
	for (unsigned i = 16; i < NAND_SURVEY_LEN; i++) {
		CHECK(out[i] == 0xFF);
	}

	if (failures) {
		printf("d878uvNandSurveyTest: %d failures\n", failures);
		return 1;
	}
	printf("d878uvNandSurveyTest: passed\n");
	return 0;
}
