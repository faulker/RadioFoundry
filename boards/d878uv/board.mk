# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The RadioFoundry Authors
# AnyTone AT-D878UVII Plus (handheld): GD32F303VG (1 MB flash, 96 KB SRAM) + SCT3258 DMR baseband + AT1846S RF chip +
# ST7735S-class 160x128 panel on an 8080 bus + 2 Gbit SPI NAND. Pin map: docs/testing/d878uv-bringup.md section 4.
PLATFORM   := gd32f30x
MCU        := gd32f303
# The image starts where the vendor bootloader starts the application (the stock 4.00 .CDI's load address)
APP_BASE   := 0x08004000
BOARD_T_NAME := AT-D878UV
# Bench knobs, e.g. D878UV_DEFS=-DD878UV_MADCTL_XOR=0xC8 to try a display orientation
D878UV_DEFS ?=
MCU_DEFS   += $(D878UV_DEFS)
# Transmit is off unless asked for (make BOARD=d878uv D878UV_TX=1): the board file's receive-only image (txguard.h)
D878UV_TX  ?= 0
MCU_DEFS   += -DD878UV_TX=$(D878UV_TX)
# The receive audio's sampling (afsk_d878uv.c): started by TIMER4, as TIMER7 is the backlight's, four readings a sample
MCU_DEFS   += -DADC_STREAM_TIMER4=1 -DSAMPLE_TAP_OVER_MIN_HZ=9600u
# Task stacks as the other GD32F303 board's until make stack-check sizes this board's chains
MCU_DEFS   += -DUI_TASK_STACK_WORDS=538 -DSTART_TASK_STACK=720 -DRADIO_TASK_STACK=660 -DHOSTLINK_TASK_STACK=612
BOARD_DIRS := boards/d878uv boards/anytone_family drivers/display/st7735 drivers/flash/spi_nand drivers/flash/nand_store drivers/input/quadrature drivers/modem/sct drivers/rf/at1846s drivers/rf/rfbus drivers/rf/subaudio \
              drivers/audio/sample_tap drivers/audio/adc_pcm drivers/audio/tone_synth drivers/audio/afsk_tonegen \
              platform/gd32f30x/gps_uart drivers/gps/nmea_line drivers/gps/gps_rx \
              drivers/bluetooth drivers/bluetooth/cmd_at boards/anytone_family/bt
# The core's storage on the NAND, with CONFIG_NAND_STORAGE
BOARD_NAND_DIRS := drivers/flash/nand_sectors drivers/flash/nand_blocks
# The 160x128 panel in 16 colors: the 4 bpp frame buffer is 10240 B and 128 rows
MCU_DEFS   += -DGFX_INDEXED=1 -DGFX_FB_BYTES=10240u -DGFX_MAX_ROWS=128u
# Hardware traits (hal/hal_traits.h): the SCT3258 is a packet modem that plays the voice
BOARD_PACKET_MODEM := y
