/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 The RadioFoundry Authors */
/* AnyTone AT-D878UVII Plus, GD32F303VG (1 MB flash, 96 KB SRAM), application behind the vendor bootloader.
 * The bootloader holds 0x08000000..0x08003FFF and starts the image at 0x08004000 (board.mk APP_BASE).
 * The image may run to 0x08100000, the end of the flash. The baseband's boot block is in the image.
 * The layout is the platform's (platform/gd32f30x/common.ld). */

MEMORY
{
	FLASH  (rx)  : ORIGIN = __app_start, LENGTH = 0x08100000 - __app_start
	RAM    (xrw) : ORIGIN = 0x20000000, LENGTH = 96K - 272
	/* The crash record and the restart cause's words, kept across a reset (platform/gd32f30x/common.ld) */
	KEPT   (rw)  : ORIGIN = 0x20000000 + 96K - 272, LENGTH = 272
}

INCLUDE common.ld
