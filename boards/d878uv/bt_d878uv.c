// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus Bluetooth: the module's supply, PA1 high (found on a radio: with it high the module holds PC11, its
// data out, high; docs/testing/d878uv-bringup.md), and the keys of its linked devices. Its transport is the family's
// (boards/anytone_family/bt/bt_uart4.c). Input task
#include "config.h"
#include "d878uv.h"
#include "pins.h"
#include "mcu_io.h"
#include "hal_time.h"

#if CONFIG_BT
// The module's supply on, then its serial line
void d878uv_bt_init(void)
{
	mcu_pin_out(PIN_BT_SUPPLY, true, false);
	anytone_bt_init();
}

bool anytone_bt_supply(bool on)
{
	if (!anytone_bt_quiet()) {
		return false;
	}
	mcu_pin_write(PIN_BT_SUPPLY, on);
	return true;
}

// From the key scan: PTT and Monitor while Bluetooth is on
uint32_t d878uv_bt_scan(void)
{
	uint8_t k = bt_dev_poll(hal_millis());
	return ((k & BT_KEY_PTT) != 0u ? 1u << KEY_PTT : 0u) | ((k & BT_KEY_MONITOR) != 0u ? 1u << KEY_BT_MONITOR : 0u);
}
#endif
