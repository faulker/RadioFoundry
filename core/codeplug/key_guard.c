// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Write-only keys over USB (key_guard.h)
#include <string.h>
#include "codeplug/key_guard.h"
#if CONFIG_KEYS_WRITE_ONLY
#include "board.h"
#include "codeplug/codeplug.h"
#include "codeplug/codeplug_kv.h"
#include "codeplug/codeplug_records.h"
#include "storage/storage.h"

#define ENTRY_HDR	4u	// key, length
#define CRC_AT		8u	// the header's CRC-32 of the entries

// The area being walked: in the flash at addr, or a sector in RAM
typedef struct {
	const uint8_t *ram;	// NULL: the flash
	uint32_t addr;
	uint32_t at, end;	// the next entry and the data's end, from the sector's start
	uint8_t head[ENTRY_HDR + CODEPLUG_TRAFFIC_HDR];	// the entry found, as far as its value goes
	uint32_t entry;		// its offset
	uint32_t key_at;	// its key octets, key_len 0 = it holds none
	uint32_t key_len;
} walk_t;

static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }

static bool get(const walk_t *w, uint32_t off, void *buf, uint32_t n)
{
	if (w->ram != NULL) {
		memcpy(buf, w->ram + off, n);
		return true;
	}
	return board.flash->read(w->addr + off, buf, n);
}

// Set w at the area's first entry. False: no area of this version there
static bool walk_begin(walk_t *w)
{
	uint8_t h[CODEPLUG_KV_HDR];
	uint32_t magic;

	if (!get(w, 0, h, sizeof h)) {
		return false;
	}
	magic = rd16(h) | (rd16(h + 2) << 16);
	w->at = h[5];
	w->end = w->at + rd16(h + 6);
	return magic == CODEPLUG_KV_MAGIC && h[4] == CODEPLUG_KV_VERSION && w->at >= CODEPLUG_KV_HDR &&
	       w->end <= STORAGE_SECTOR;
}

// The next entry; false at the end. One that doesn't fit counts as key octets to the sector's end
static bool walk_next(walk_t *w)
{
	uint32_t left = w->end - w->at;
	uint32_t n = left < sizeof w->head ? left : sizeof w->head;

	if (w->at >= w->end) {
		return false;
	}
	memset(w->head, 0, sizeof w->head);
	w->entry = w->at;
	if (!get(w, w->at, w->head, n) || left < ENTRY_HDR || rd16(w->head + 2) > left - ENTRY_HDR) {
		w->key_at = w->at;
		w->key_len = STORAGE_SECTOR - w->at;
		w->at = w->end;
		return true;
	}
	uint32_t key = rd16(w->head), len = rd16(w->head + 2);
	uint32_t skip = len;	// no key octets

	if (key >= CODEPLUG_KEY_SYS_KEY && key < CODEPLUG_KEY_CH_TAG) {
		skip = 0;
	} else if (key >= CODEPLUG_KEY_TRAFFIC && key < CODEPLUG_KEY_ZONE_TAG && len > CODEPLUG_TRAFFIC_HDR) {
		skip = CODEPLUG_TRAFFIC_HDR;
	}
	w->key_at = w->at + ENTRY_HDR + skip;
	w->key_len = len - skip;
	w->at += ENTRY_HDR + len;
	return true;
}

// 0xFF over the part of [at, at + n) that buf, len bytes read from from, holds
static void blank(uint32_t from, uint8_t *buf, uint32_t len, uint32_t at, uint32_t n)
{
	uint32_t lo = at > from ? at : from;
	uint32_t hi = at + n < from + len ? at + n : from + len;

	if (lo < hi) {
		memset(buf + (lo - from), 0xFF, hi - lo);
	}
}

// The CRC of the area's entries, with the key octets as a host reads them (hidden) or as they are
static uint32_t area_crc(walk_t *w, bool hidden)
{
	uint32_t crc = 0;

	if (!walk_begin(w)) {
		return 0;
	}
	while (walk_next(w)) {
		for (uint32_t at = w->entry; at < w->at;) {
			uint8_t b[16];
			uint32_t n = w->at - at < sizeof b ? w->at - at : sizeof b;

			if (!get(w, at, b, n)) {
				memset(b, 0xFF, n);
			}
			if (hidden) {
				blank(at, b, n, w->key_at, w->key_len);
			}
			crc = storage_crc32(crc, b, n);
			at += n;
		}
	}
	return crc;
}

static void put_crc(uint8_t c[4], uint32_t crc)
{
	for (int i = 0; i < 4; i++) {
		c[i] = (uint8_t)(crc >> (8 * i));
	}
}

void key_guard_mask(uint32_t addr, uint8_t *buf, uint32_t len)
{
	const hal_flash_map_t *m = storage_map();

	if (m == NULL) {
		return;
	}
	blank(addr, buf, len, m->settings_addr, m->settings_size);
	blank(addr, buf, len, m->journal_addr, 2u * STORAGE_SECTOR);
	blank(addr, buf, len, m->staging_addr, m->staging_size);

	uint32_t area = m->openfw_eeprom + CODEPLUG_KV_ADDR;
	if (addr >= area + STORAGE_SECTOR || addr + len <= area) {
		return;
	}
	// An area of ours is masked whatever codeplug_foreign() says: that follows the channel records, which a host writes
	walk_t w = { .addr = area };
	if (!walk_begin(&w)) {
		// Another firmware's bytes are no keys of ours, and a backup needs them. Our magic with a version or a length
		// this build can't walk may hold keys, and so may an area that can't be read
		uint8_t g[4];
		if (!codeplug_foreign() || !get(&w, 0, g, sizeof g) ||
		    (rd16(g) | (rd16(g + 2) << 16)) == CODEPLUG_KV_MAGIC) {
			blank(addr, buf, len, area, STORAGE_SECTOR);
		}
		return;
	}
	blank(addr, buf, len, area + w.end, STORAGE_SECTOR - w.end);	// what a longer area left behind
	while (walk_next(&w)) {
		blank(addr, buf, len, area + w.key_at, w.key_len);
	}
	if (addr < area + CRC_AT + 4u && addr + len > area + CRC_AT) {
		uint8_t c[4];
		put_crc(c, area_crc(&w, true));
		for (uint32_t i = 0; i < sizeof c; i++) {
			uint32_t a = area + CRC_AT + i;
			if (a >= addr && a < addr + len) {
				buf[a - addr] = c[i];
			}
		}
	}
}

void key_guard_fill(uint32_t addr, uint8_t *sector)
{
	const hal_flash_map_t *m = storage_map();
	bool changed = false;

	if (m == NULL || addr != m->openfw_eeprom + CODEPLUG_KV_ADDR ||
	    codeplug_kv_check(sector) != CODEPLUG_KV_VALID) {
		return;
	}
	walk_t in = { .ram = sector };
	if (!walk_begin(&in)) {
		return;
	}
	while (walk_next(&in)) {
		if (in.key_len == 0 || !key_guard_hidden(sector + in.key_at, in.key_len)) {
			continue;
		}
		walk_t old = { .addr = addr };
		bool more = walk_begin(&old);
		while (more && (more = walk_next(&old))) {
			// A traffic key by its system, algorithm and key ID, in whatever record; a secret by its record
			bool traffic = rd16(in.head) >= CODEPLUG_KEY_TRAFFIC;
			bool same = traffic ? rd16(old.head) >= CODEPLUG_KEY_TRAFFIC &&
					      memcmp(old.head + ENTRY_HDR, in.head + ENTRY_HDR, 4) == 0
					    : rd16(old.head) == rd16(in.head);
			if (same && old.key_len == in.key_len) {
				if (!get(&old, old.key_at, sector + in.key_at, in.key_len)) {
					memset(sector + in.key_at, 0xFF, in.key_len);
				}
				changed = true;
				break;
			}
		}
	}
	if (changed) {
		walk_t all = { .ram = sector };
		put_crc(sector + CRC_AT, area_crc(&all, false));
	}
}
#endif
