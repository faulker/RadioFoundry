// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus GPS: the module on the MCU's second USART (PA2 TX, PA3 RX), 9600 8N1, through the platform's GPS
// driver (gps_uart/). Receive only: the module's own output is parsed as it comes, and PA2 stays an input. Its supply
// is RF chip output GPIO2 (rf_gpio.h, d878uv_gps_power in radio_d878uv.c)
#include "config.h"
#include "d878uv.h"
#include "pins.h"
#include "gps_uart/gps_uart.h"

#if CONFIG_GPS	// off: the driver and its interrupt handler are left out, and the radio has no GPS
// pins.h gives a pin as "port, mask"
#define PORT_OF(p)		PORT_OF_(p)
#define PORT_OF_(port, mask)	port
#define MASK_OF(p)		MASK_OF_(p)
#define MASK_OF_(port, mask)	mask

static const mcu_gps_cfg_t gps = {
	.uart = MCU_USART2, .irq = MCU_USART2_IRQn,
	.rx_port = PORT_OF(PIN_GPS_RX), .rx_pin = MASK_OF(PIN_GPS_RX),
	.baud = 9600,
	// The supply waits for the radio task's first status poll, and the module then takes about a second to speak
	.listen_ms = 10000,
	.power = d878uv_gps_power,
};

void MCU_USART2_HANDLER(void)
{
	mcu_gps_irq();
}

// Start listening for the module (board_init)
void d878uv_gps_init(void)
{
	mcu_gps_init(&gps);
}
#endif
