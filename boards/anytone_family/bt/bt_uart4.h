// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The AnyTone family's Bluetooth module on UART4 (bt_uart4.c), with CONFIG_BT. The board's pins.h gives PIN_BT_TX,
// PIN_BT_RX, BT_TX_AF and BT_RX_AF. Input task
#ifndef ANYTONE_BT_UART4_H
#define ANYTONE_BT_UART4_H

#include <stdbool.h>
#include <stdint.h>
#include "bluetooth/bt_dev.h"

// From the board's input init, with the module's supply on
void anytone_bt_init(void);

// The board gives these
bool anytone_bt_supply(bool on);	// the module's supply, only while anytone_bt_quiet; false: not now
bool anytone_bt_quiet(void);		// no audio path live that the module's set-up would disturb
uint8_t anytone_bt_radio_audio(void);	// what the radio's audio does (bt_cmdset.h BT_RADIO_*)
void anytone_bt_route(uint8_t path, bool local);	// with CONFIG_BT_AUDIO: the hands-free path (bt_dev.h BT_ROUTE_*)

#endif
