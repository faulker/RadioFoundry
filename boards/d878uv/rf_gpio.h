// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus: the AT1846S's GPIO words. Receive: the front end needs GPIO0 driven high (about 48 dB) and GPIO7
// driven low (about 15 dB), against the shared init's word (GPIO0 on its internal function), measured on the hotspot's
// signal on 432.775 MHz (docs/testing/d878uv-bringup.md session 43); GPIO3 driven high, as on its own function its
// signal reached the speaker as a steady tone, in DMR and FM alike (sessions 45, 47); GPIO6 keeps its squelch output;
// GPIO4, the receive switch, stays released. Transmit: the same, but GPIO3 driven low: it enables the microphone
// (2026-12-03: held high, the transmitted voice was a faint leak under a hiss; low, clear speech at the hotspot)
// GPIO2 driven high is the GPS module's supply (2026-12-25: its serial lines PA2 and PA3 go high with it alone; released
// or driven low they stay clamped low), so it is added to both words while the GPS is on
#ifndef D878UV_RF_GPIO_H
#define D878UV_RF_GPIO_H
#include <stdint.h>
#include "rf/at1846s/at1846s.h"

#define D878UV_RF_GPIO_COMMON	(AT1846S_GPIO(0, AT1846S_GPIO_OUT_HIGH) | AT1846S_GPIO(6, AT1846S_GPIO_FUNC) | \
				 AT1846S_GPIO(7, AT1846S_GPIO_OUT_LOW))
#define D878UV_RF_GPIO_RX	((uint16_t)(D878UV_RF_GPIO_COMMON | AT1846S_GPIO(3, AT1846S_GPIO_OUT_HIGH)))
#define D878UV_RF_GPIO_TX	((uint16_t)(D878UV_RF_GPIO_COMMON | AT1846S_GPIO(3, AT1846S_GPIO_OUT_LOW)))
#define D878UV_RF_GPIO_GPS	AT1846S_GPIO(2, AT1846S_GPIO_OUT_HIGH)

// GPIO5 driven low: the transmitter's way to the antenna on VHF (2026-12-30, 146.550 MHz at Low: 31 dB more on an RTL-SDR
// beside the radio than with it released or high; no other line moved the level 2 dB). UHF keeps it released, as its
// power levels were first checked; low is not tried there
#define D878UV_RF_GPIO_TX_VHF	AT1846S_GPIO(5, AT1846S_GPIO_OUT_LOW)
#define D878UV_RF_VHF_BELOW_HZ	300000000u

// The transmit path's bits for a transmission on hz, on top of either word while keyed (the turn-off tail sends the
// receive word)
static inline uint16_t d878uv_rf_gpio_tx_path(uint32_t hz)
{
	return hz < D878UV_RF_VHF_BELOW_HZ ? D878UV_RF_GPIO_TX_VHF : 0u;
}

#endif
