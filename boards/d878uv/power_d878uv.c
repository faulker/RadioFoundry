// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus power: the LED (leds.h), the battery (battery_scale.h) and the power switch. The switch is the volume knob's, mechanical: the MCU
// loses power with it, so the radio is on while this runs, and there is no hold line to drive. The
// volume knob is the pot on PC2 (volume.h)
#include "d878uv.h"
#include "pins.h"
#include "mcu_io.h"
#include "leds.h"
#include "volume.h"
#include "battery_scale.h"
#include "hal_time.h"
#include "power/battery/battery.h"
#include "radio/volume_pot.h"

static battery_avg_t bat;

static void init(void)
{
	mcu_pin_out(GPIOE, LED_PE_ALL, false, false);	// all three colors off
	mcu_pin_analog(GPIOC, MCU_PIN(1) | MCU_PIN(2));	// the battery (battery_scale.h), the volume knob (volume.h)
	mcu_adc_init();
}

static void latch(bool on)
{
	(void)on;	// nothing to hold: the switch cuts the supply itself
}

// Required: the core calls it from its main loop without a NULL check (core/app/power_off.c). The switch cuts the supply
// itself, so a running radio is never at off
static bool switch_off(void)
{
	return false;
}

// One reading of the battery in mV, for the average
static uint32_t battery_read_mv(void)
{
	return battery_scale_mv(mcu_adc_read(BAT_ADC_CH));
}

// The battery's averaged voltage in mV
static uint16_t battery_mv(void)
{
	return battery_avg_mv(&bat, hal_millis(), battery_read_mv);
}

// The battery's charge in percent, from its voltage
static uint8_t battery_pct(void)
{
	return battery_linear_pct(battery_mv(), BAT_EMPTY_MV, BAT_FULL_MV);
}

static volume_pot_t pot;
static const volume_pot_cal_t pot_cal = VOL_POT_CAL;

static int8_t volume(void)
{
	return volume_pot_percent(&pot, &pot_cal, mcu_adc_read(VOL_ADC_CH));
}

static void led(uint8_t which, bool on)
{
	uint16_t m = led_pe_mask(which);
	if (m != 0) {
		mcu_pin_write(GPIOE, m, on);
	}
}

const hal_power_t d878uv_power = {
	.init = init,
	.latch = latch,
	.battery_mv = battery_mv,
	.battery_pct = battery_pct,
	.volume = volume,
	.switch_off = switch_off,
	.led = led,
};
