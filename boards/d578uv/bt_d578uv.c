// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D578UV Bluetooth: the keys of the module's linked devices. The module's transport is the family's
// (boards/anytone_family/bt/bt_uart4.c); its supply is the shift register's bit 0x02 (radio_d578uv.c), on from
// power-on. The PRO has the module directly, the PLUS behind the APRS add-on board
#include "config.h"
#include "d578uv.h"
#include "hal_time.h"

#if CONFIG_BT
// From the key scan: PTT and Monitor while Bluetooth is on
uint32_t d578uv_bt_scan(void)
{
	uint8_t k = bt_dev_poll(hal_millis());
	uint32_t bits = ((k & BT_KEY_PTT) != 0u ? 1u << KEY_PTT : 0u) |
			((k & BT_KEY_MONITOR) != 0u ? 1u << KEY_BT_MONITOR : 0u);
#if CONFIG_BT01
	int8_t bit = d578uv_mic_key_bit(bt_dev_mic_key());	// a BT01's keys are the keypad microphone's
	if (bit >= 0) {
		bits |= 1u << bit;
	}
#endif
	return bits;
}
#endif
