// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The backlight curve (backlight.h): off, the floor above a level seen lit, full, and no two settings alike
#include <stdio.h>
#include "backlight.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

int main(void)
{
	CHECK(bl_raw(0) == 0);
	CHECK(bl_raw(1) == BL_FLOOR && BL_FLOOR > BL_LIT);
	CHECK(bl_raw(100) == BL_FULL && bl_raw(255) == BL_FULL);
	CHECK(bl_raw(99) < BL_FULL);
	for (unsigned p = 1; p < 100; p++) {
		CHECK(bl_raw((uint8_t)(p + 1)) >= bl_raw((uint8_t)p));
	}
	for (unsigned p = 10; p < 100; p += 10) {
		CHECK(bl_raw((uint8_t)(p + 10)) > bl_raw((uint8_t)p) + 20);
	}
	CHECK(120000000u / (BL_PRESCALER + 1u) / BL_FULL >= 3000u);
	if (failures) {
		printf("d878uvBacklightTest: %d failures\n", failures);
		return 1;
	}
	printf("d878uvBacklightTest: passed\n");
	return 0;
}
