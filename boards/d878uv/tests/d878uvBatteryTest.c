// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The AT-D878UVII Plus battery scale (battery_scale.h): the two readings recorded on the radio, and the levels' order
#include <stdio.h>
#include "battery_scale.h"
#include "power/battery/battery.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

int main(void)
{
	CHECK(battery_scale_mv(0) == 0);
	CHECK(battery_scale_mv(1856) == 5981);		// just after it switched itself off flat
	CHECK(battery_scale_mv(2495) == 8040);		// a charged pack
	CHECK(battery_scale_mv(4095) < 65536u);		// fits hal_power_t.battery_mv
	CHECK(battery_linear_pct(battery_scale_mv(1856), BAT_EMPTY_MV, BAT_FULL_MV) == 0);
	CHECK(battery_linear_pct(battery_scale_mv(2495), BAT_EMPTY_MV, BAT_FULL_MV) == 91);
	CHECK(BAT_EMPTY_MV < BAT_LOW_MV && BAT_LOW_MV < BAT_FULL_MV);
	if (failures) {
		printf("d878uvBatteryTest: %d failures\n", failures);
		return 1;
	}
	printf("d878uvBatteryTest: passed\n");
	return 0;
}
