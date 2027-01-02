// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus SPI NAND (Kioxia, ID 98 EB 40 measured) on the family's bit-banged bus, shared through
// drivers/flash/nand_store. The factory calibration is read from it, never written. Without CONFIG_NAND_STORAGE (this
// board's default until the radio's own blocks are surveyed) the write window is empty and the chip is read only; with
// it the core's storage lives in RadioFoundry's own block range (nand_store_cfg.h), the only blocks the driver will
// program or erase
#include "d878uv.h"
#include "config.h"
#include "hal_time.h"
#include "../anytone_family/nand_gpio.h"
#include "flash/nand_store/nand_store.h"
#if CONFIG_DIAG
#include "nand_survey.h"
#endif
#include "nand_store_cfg.h"	// without the storage too: the raw read keeps off its blocks (OWN_ADDR)

#define PAGE		2048u
#define PPB		64u

static spi_nand_t nand = {
	.bus = &nand_gpio_bus,
	.page_size = PAGE,
	.spare_size = 64,
	.pages_per_block = PPB,
	.blocks = 2048,
#if CONFIG_NAND_STORAGE
	// Feature 0xB0: ECC on, Kioxia's high speed read off (the stock firmware leaves it on; the internal data move
	// needs it off). Every block locked (0xA0 = 0x38) except during a program or erase
	.config = 0x10,
	.lock_all = 0x38,
	.write_first = NAND_STORE_IDDB_FIRST,
	.write_blocks = NAND_STORE_IDDB_BLOCKS + NAND_STORE_SECTORS_BLOCKS,
#endif
};

#if CONFIG_NAND_STORAGE
// The core's areas: the codeplug images at the addresses the core's defaults use, the ID database's 24 MB from EXT
#define SECTORS		(0x260000u / NAND_SECTORS_SECTOR)
#define EXT		0x120000u
_Static_assert(EXT + (uint32_t)NAND_STORE_IDDB_LOGICAL * PPB * PAGE == 0x1920000u, "the map follows the database's end");
static const hal_flash_map_t map = {
	.settings_addr = 0x011000u,
	.settings_size = 0x008000u,	// 8 sectors
	.journal_addr = 0x019000u,	// 2 sectors
	.openfw_eeprom = 0x000000u,
	.openfw_flash = 0x020000u,
	.openfw_end = 0x1920000u,
	.calibration_addr = 0,
	.calibration_size = 0,
	.native_addr = 0x1920000u,	// the sector layer's 0x120000
	.native_size = 0x100000u,
	.staging_addr = 0x1A20000u,	// its 0x220000
	.staging_size = 0x040000u,
};

// The factory's block test leaves ten 0x55 bytes at the start of a block, the rest erased (read on a radio)
static const uint8_t factory_mark[10] = { 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55 };
static uint16_t sector_map[SECTORS];
static uint8_t block_live[NAND_STORE_SECTORS_BLOCKS];
static uint8_t block_flags[NAND_STORE_SECTORS_BLOCKS];
static uint32_t block_order[NAND_STORE_SECTORS_BLOCKS];
static uint16_t ext_map[NAND_STORE_IDDB_LOGICAL];
static uint8_t ext_flags[NAND_STORE_IDDB_BLOCKS];
#endif

static const nand_store_cfg_t store = {
	.nand = &nand,
	.bbt = true,	// a chip without the table reads as given
#if CONFIG_NAND_STORAGE
	.map = &map,
	.sectors = SECTORS,
	.sector_map = sector_map,
	.block_live = block_live,
	.block_flags = block_flags,
	.block_order = block_order,
	.factory_mark = factory_mark,
	.factory_mark_len = sizeof(factory_mark),
	.ext_blocks = NAND_STORE_IDDB_BLOCKS,
	.ext_logical = NAND_STORE_IDDB_LOGICAL,
	.ext_addr = EXT,
	.ext_map = ext_map,
	.ext_flags = ext_flags,
#endif
};

static cal878_t cal;
static bool cal_read;
static uint32_t cal_ecc_fails;

// The calibration's current copy, read past ECC: its pages report ECC failures with correct bytes (measured). The
// failures are counted
static void read_cal(void)
{
	static const uint32_t copies[2] = { CAL878_ADDR_A, CAL878_ADDR_B };
	static uint8_t head[CAL878_HEAD_LEN];
	uint8_t m[8];

	for (unsigned i = 0; i < 2u && !cal_read; i++) {
		cal_read = nand_store_read_any(copies[i] + CAL878_MARKS_OFFSET, m, sizeof(m), &cal_ecc_fails) &&
			   cal878_current(m) && nand_store_read_any(copies[i], head, sizeof(head), &cal_ecc_fails) &&
			   cal878_parse(head, sizeof(head), &m[4], &cal);
	}
}

bool d878uv_nand_init(void)
{
	nand_gpio_pins_init();
	if (!nand_store_init(&store)) {
		return false;
	}
	read_cal();
	return true;
}

const cal878_t *d878uv_cal(void)
{
	return cal_read ? &cal : NULL;
}

uint32_t d878uv_cal_ecc_fails(void)
{
	return cal_ecc_fails;
}

#if CONFIG_DIAG
// Where RadioFoundry's own blocks start, the last ones of the chip: the settings and the codeplug's keys are there
#define OWN_ADDR	((uint32_t)NAND_STORE_IDDB_FIRST * PPB * PAGE)

// Physical addresses, past the bad-block table and ECC: the survey is about the chip as it is. Reads only, and with
// write-only keys none of RadioFoundry's own blocks
bool d878uv_nand_peek(uint32_t addr, uint8_t *out, uint8_t n)
{
	if (CONFIG_KEYS_WRITE_ONLY && !nand_survey_readable(addr, n, OWN_ADDR)) {
		return false;
	}
	nand_store_lock();
	bool ok = nand_store_ready() && spi_nand_read_any(&nand, addr, out, n, NULL);
	nand_store_unlock();
	return ok;
}

// One block's summary (nand_survey_put). The lock is given back between pages, so other readers wait a page at most
bool d878uv_nand_survey(uint16_t block, uint8_t *out)
{
	const uint32_t base = (uint32_t)block * PPB * PAGE;
	uint8_t buf[128];
	nand_survey_t s;
	bool bad = false;

	nand_store_lock();
	bool ok = nand_store_ready() && spi_nand_block_bad(&nand, block, &bad);
	nand_store_unlock();
	nand_survey_begin(&s, bad);
	for (uint32_t p = 0; ok && p < PPB; p++) {
		uint32_t failed = 0;
		nand_store_lock();
		for (uint32_t c = 0; ok && c < PAGE; c += sizeof(buf)) {
			uint32_t at = p * PAGE + c;
			ok = spi_nand_read_any(&nand, base + at, buf, sizeof(buf), &failed);
			nand_survey_add(&s, at, buf, sizeof(buf), PAGE, PPB * PAGE);
		}
		nand_store_unlock();
		s.ecc_failed = (uint8_t)(s.ecc_failed + (failed != 0u));
		if (p % 8u == 7u) {
			hal_delay_ms(1);	// block after block: the idle task feeds the watchdog
		}
	}
	if (CONFIG_KEYS_WRITE_ONLY && !nand_survey_readable(base, PPB * PAGE, OWN_ADDR)) {
		nand_survey_hide(&s);
	}
	nand_survey_put(&s, out);
	return ok;
}
#endif
