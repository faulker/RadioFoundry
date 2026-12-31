// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The AT1846S's GPIO words on this radio (rf_gpio.h): receive as measured in sessions 43-47; transmit the same but
// GPIO3 driven low, the microphone's enable (2026-12-03)
#include <stdio.h>
#include "rf_gpio.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
	CHECK(D878UV_RF_GPIO_RX == 0x90C3u);
	CHECK(D878UV_RF_GPIO_TX == 0x9083u);
	// Only GPIO3 (bits 7:6) differs: high on receive (its tone kept off the speaker), low on transmit (the mic on)
	CHECK(((D878UV_RF_GPIO_RX ^ D878UV_RF_GPIO_TX) & ~(3u << 6)) == 0u);
	CHECK(((D878UV_RF_GPIO_TX >> 6) & 3u) == AT1846S_GPIO_OUT_LOW);
	CHECK(((D878UV_RF_GPIO_RX >> 6) & 3u) == AT1846S_GPIO_OUT_HIGH);
	// The GPS supply is GPIO2 driven high (2026-12-25) and nothing else; both words leave GPIO2 released for it
	CHECK(D878UV_RF_GPIO_GPS == 0x0030u);
	CHECK(((D878UV_RF_GPIO_RX | D878UV_RF_GPIO_TX) & D878UV_RF_GPIO_GPS) == 0u);
	// VHF transmits with GPIO5 driven low (2026-12-30: 31 dB more at 146.550 MHz), the APRS frequency included; UHF leaves
	// it released. Neither word nor the GPS supply uses GPIO5
	CHECK(d878uv_rf_gpio_tx_path(144390000u) == AT1846S_GPIO(5, AT1846S_GPIO_OUT_LOW));
	CHECK(d878uv_rf_gpio_tx_path(136000000u) == 0x0800u && d878uv_rf_gpio_tx_path(174000000u) == 0x0800u);
	CHECK(d878uv_rf_gpio_tx_path(400000000u) == 0u && d878uv_rf_gpio_tx_path(480000000u) == 0u);
	CHECK(((D878UV_RF_GPIO_RX | D878UV_RF_GPIO_TX | D878UV_RF_GPIO_GPS) & (3u << 10)) == 0u);
	printf("d878uvRfGpioTest: %s\n", fails ? "FAILED" : "all passed");
	return fails != 0;
}
