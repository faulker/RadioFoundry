// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus APRS (hal_afsk.h). Receive: the RF chip's demodulated FM audio on PC0, sampled at 9600 Hz (eight
// samples a bit at 1200 baud) by the shared sample tap for the core's AFSK demodulator. PC0 carries it with the squelch
// closed and the speaker off, so packets decode in silence (measured, docs/testing/d878uv-bringup.md).
//
// Four readings are averaged into a sample (SAMPLE_TAP_OVER_MIN_HZ, board.mk): the pin carries noise past the sample
// rate. TIMER4 starts the conversions, as the backlight has TIMER7 (display_d878uv.c).
//
// Transmit: the RF chip's tone generator in place of the microphone, retuned at each symbol by TIMER6's interrupt
// (drivers/audio/afsk_tonegen; docs/spec/hardware-dm1701.md 5.8 and 5.10 for the chip). One write takes about 60 us of
// an 833 us symbol. Only in an image that may transmit (txguard.h).
#include "config.h"
#include "d878uv.h"

#if D878UV_AFSK_TX
#include "mcu_io.h"
#include "audio/afsk_tonegen/afsk_tonegen.h"

#define SYM_TIM_N	7u			// the STM32 naming's TIM7: the GD32's TIMER6
#define SYM_TIMER	MCU_TIM(SYM_TIM_N)
#define SYM_IRQ_PRIORITY	3		// above the RTOS's syscall level: the handler makes no RTOS calls

static void (*volatile sym_tick)(void);

static void sym_stop(void)
{
	NVIC_DisableIRQ(MCU_TIM7_IRQn);
	MCU_TIM_CR1(SYM_TIMER) = 0;
	MCU_TIM_DIER(SYM_TIMER) = 0;
	MCU_TIM_SR(SYM_TIMER) = 0;
	NVIC_ClearPendingIRQ(MCU_TIM7_IRQn);
}

static void sym_start(uint32_t period_us, void (*tick)(void))
{
	mcu_tim_clock_on(SYM_TIM_N);
	sym_stop();
	sym_tick = tick;
	MCU_TIM_CR1(SYM_TIMER) = MCU_TIM_CR1_URS;
	MCU_TIM_PSC(SYM_TIMER) = SystemCoreClock / 1000000u - 1u;	// 1 us ticks
	MCU_TIM_ARR(SYM_TIMER) = period_us - 1u;
	MCU_TIM_EGR(SYM_TIMER) = MCU_TIM_EGR_UG;
	MCU_TIM_SR(SYM_TIMER) = 0;
	MCU_TIM_DIER(SYM_TIMER) = MCU_TIM_DIER_UIE;
	NVIC_SetPriority(MCU_TIM7_IRQn, SYM_IRQ_PRIORITY);
	NVIC_EnableIRQ(MCU_TIM7_IRQn);
	MCU_TIM_CR1(SYM_TIMER) = MCU_TIM_CR1_URS | MCU_TIM_CR1_CEN;
}

void MCU_TIM7_HANDLER(void)
{
	MCU_TIM_SR(SYM_TIMER) = 0;
	sym_tick();
	__DSB();	// the flag's clear lands before the return, or the interrupt runs again
}

static const afsk_tonegen_board_t tonegen = {
	.begin = d878uv_afsk_begin,
	.tone = d878uv_afsk_tone,
	.end = d878uv_afsk_end,
	.timer_start = sym_start,
	.timer_stop = sym_stop,
};
#endif

#if CONFIG_APRS_RX
#include "pins.h"
#include "audio/sample_tap/tap_lend.h"

#define SAMPLE_HZ	9600u
#define RING_LEN	1024u	// the DMA's buffer and the ring, 512 each: 53 ms of samples, read every 25 ms

static uint16_t ring_buf[RING_LEN];

// The core calls these while the radio receives FM on the APRS frequency
static bool rx_start(void)
{
	static const tap_lend_cfg_t cfg = { { PIN_RX_AUDIO }, ADC_RX_AUDIO, ring_buf, RING_LEN };

	tap_lend_setup(&cfg);
	return tap_lend_rx_start(SAMPLE_HZ);
}

static uint16_t rx_read(int16_t *buf, uint16_t max)
{
	return tap_lend_rx_read(buf, max, true);
}

#endif

#if CONFIG_APRS_RX || D878UV_AFSK_TX
// Once, from the radio's init
void d878uv_afsk_init(void)
{
#if D878UV_AFSK_TX
	mcu_tim_clock_on(SYM_TIM_N);	// sym_stop() may come before the first start
	afsk_tonegen_attach(&tonegen);
#endif
}

const hal_afsk_t d878uv_afsk = {
#if D878UV_AFSK_TX
	AFSK_TONEGEN_TX,
#endif
#if CONFIG_APRS_RX
	.rx_rate_hz = HAL_AFSK_RX_RATE(SAMPLE_HZ),
	.rx_start = rx_start,
	.rx_read = rx_read,
	.rx_stop = tap_lend_rx_stop,
	.rx_ungated = true,
#endif
};
#endif
