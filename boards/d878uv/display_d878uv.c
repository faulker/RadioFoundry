// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus display: 1.77" 160x128 ST7735S-class TFT on the family's 8080 bus (boards/anytone_family). The data
// lines PE7-PE14 are also the keypad rows: the key scan and a flush take turns (d878uv_display_lock). Backlight on PB0,
// dimmed by TIMER7
#include "d878uv.h"
#include "config.h"
#include "pins.h"
#include "platform.h"
#include "backlight.h"
#include "mcu_io.h"
#include "../anytone_family/lcd8080_gpio.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include "app/rtos_static.h"

#define LCD_W		160u
#define LCD_H		128u

static bool ready;
static SemaphoreHandle_t lock;

// The type's landscape with red and blue swapped: the panel is BGR (measured with the pin probe: 0xF800 showed blue).
// The orientation bits are checked on the radio (docs/testing/d878uv-bringup.md)
static const st7735_t panel = {
	.bus = &lcd8080_bus,
	.type = 0,
	.madctl_xor = D878UV_MADCTL_XOR,
	.width = LCD_W,
	.height = LCD_H,
};

void d878uv_display_lock(void)
{
	if (lock != NULL && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
		xSemaphoreTake(lock, portMAX_DELAY);
	}
}

void d878uv_display_unlock(void)
{
	if (lock != NULL && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
		xSemaphoreGive(lock);
	}
}

// PB0 as TIMER7 channel 1's complementary output, PWM mode 0: on while the count is below the compare value. With only
// the complementary side enabled the output follows the reference uninverted, so high = on as for the plain pin. The
// platform's ADC stream (sample_tap) runs on the same timer: this board doesn't build it
#define BL_TIMER		TIMER7_BASE
#define BL_CCHP			GD32_REG(BL_TIMER + 0x44u)
#define BL_CCHP_POEN		(1u << 15)	// the timer's outputs on
#define BL_CHCTL2_CH1NEN	(1u << 6)

static void backlight_init(void)
{
	mcu_pin_out(PIN_BACKLIGHT, false, false);
	RCU_APB2EN |= RCU_APB2EN_TIMER7EN;
	(void)RCU_APB2EN;
	TIMER_CTL0(BL_TIMER) = 0;
	TIMER_PSC(BL_TIMER) = BL_PRESCALER;
	TIMER_CAR(BL_TIMER) = BL_FULL - 1u;
	TIMER_CHCTL0(BL_TIMER) = (TIMER_CHCTL_PWM0 | TIMER_CHCTL_PRELOAD) << 8;	// channel 1
	TIMER_CHCV(BL_TIMER, 1) = 0;
	TIMER_CHCTL2(BL_TIMER) = BL_CHCTL2_CH1NEN;
	BL_CCHP = BL_CCHP_POEN;
	TIMER_SWEVG(BL_TIMER) = TIMER_SWEVG_UPG;
	TIMER_CTL0(BL_TIMER) = TIMER_CTL0_ARSE | TIMER_CTL0_CEN;
	mcu_pin_af(PIN_BACKLIGHT, 0, false);
}

static void init(void)
{
	lock = RTOS_MUTEX();
	lcd8080_pins_init();
	backlight_init();
	st7735_init(&panel);
	ready = true;
}

static void flush(const void *fb, const uint16_t *palette, uint16_t y0, uint16_t y1)
{
	if (ready) {
		d878uv_display_lock();
		st7735_write_rows_indexed(&panel, (const uint8_t *)fb, palette, y0, y1);
		d878uv_display_unlock();
	}
}

#if D878UV_BENCH_STEPS
// The bench runner's own drawing, with the display's lock already held (bench_d878uv.c)
void d878uv_display_fill(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t rgb565)
{
	if (ready) {
		st7735_fill_raw(&panel, x0, y0, x1, y1, rgb565);
	}
}
#endif

static void set_backlight(uint8_t percent)
{
	TIMER_CHCV(BL_TIMER, 1) = bl_raw(percent);
}

const hal_display_t d878uv_display = {
	.width = LCD_W,
	.height = LCD_H,
	.bpp = 4,
	.inset_top = DISPLAY_INSET_TOP,
	.inset_bottom = DISPLAY_INSET_BOTTOM,
	.inset_left = DISPLAY_INSET_LEFT,
	.inset_right = DISPLAY_INSET_RIGHT,
	.init = init,
	.flush_indexed = flush,
	.set_backlight = set_backlight,
};
