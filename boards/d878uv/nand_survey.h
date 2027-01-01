// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// One NAND block summed up for the storage survey (tools/d878_nand_survey.py): what tells a blank block from one the stock
// firmware uses. Pure: nand_d878uv.c feeds it the block as read, d878uvNandSurveyTest checks it
#ifndef D878UV_NAND_SURVEY_H
#define D878UV_NAND_SURVEY_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define NAND_SURVEY_LEN		32u	// a summary on the debug link (nand_survey_put)
#define NAND_SURVEY_HEAD	8u
#define NAND_SURVEY_TAIL	8u
#define NAND_SURVEY_NONE	0xFFu	// first and last: no page with data

typedef struct {
	bool bad;			// the factory's bad-block mark
	uint8_t pages, first, last;	// pages with a byte that isn't 0xFF, the first and the last of them
	uint8_t ecc_failed;		// pages whose ECC failed
	uint32_t bytes;			// bytes that aren't 0xFF
	uint32_t hash;			// FNV-1a over the block: the same block read again, changed or not
	uint8_t head[NAND_SURVEY_HEAD], tail[NAND_SURVEY_TAIL];
	bool page_used;			// the page being read has data
} nand_survey_t;

// Whether len bytes at addr all lie under limit, the first byte of RadioFoundry's own storage: with write-only keys
// (CONFIG_KEYS_WRITE_ONLY) a raw read of the rest would give out what key_guard.h hides
static inline bool nand_survey_readable(uint32_t addr, uint32_t len, uint32_t limit)
{
	return addr < limit && len <= limit - addr;
}

// The bytes and the hash of a block that may hold keys taken out of its summary; the counts stay
static inline void nand_survey_hide(nand_survey_t *s)
{
	memset(s->head, 0xFF, sizeof(s->head));
	memset(s->tail, 0xFF, sizeof(s->tail));
	s->hash = 0;
}

static inline void nand_survey_begin(nand_survey_t *s, bool bad)
{
	memset(s, 0, sizeof(*s));
	s->bad = bad;
	s->first = s->last = NAND_SURVEY_NONE;
	s->hash = 2166136261u;
}

// The next n bytes of the block, at offset at of its size bytes; in order, never across a page's end
static inline void nand_survey_add(nand_survey_t *s, uint32_t at, const uint8_t *d, uint32_t n, uint32_t page_size,
				   uint32_t size)
{
	if (at % page_size == 0u) {
		s->page_used = false;
	}
	for (uint32_t i = 0; i < n; i++, at++) {
		s->hash = (s->hash ^ d[i]) * 16777619u;
		if (at < NAND_SURVEY_HEAD) {
			s->head[at] = d[i];
		}
		if (at >= size - NAND_SURVEY_TAIL) {
			s->tail[at - (size - NAND_SURVEY_TAIL)] = d[i];
		}
		if (d[i] == 0xFFu) {
			continue;
		}
		s->bytes++;
		if (!s->page_used) {
			s->page_used = true;
			s->pages++;
			s->last = (uint8_t)(at / page_size);
			if (s->first == NAND_SURVEY_NONE) {
				s->first = s->last;
			}
		}
	}
}

// bad, pages, first, last, ECC failures, 3 spare, bytes and hash little-endian, head, tail
static inline void nand_survey_put(const nand_survey_t *s, uint8_t out[NAND_SURVEY_LEN])
{
	const uint8_t h[8] = { s->bad, s->pages, s->first, s->last, s->ecc_failed, 0, 0, 0 };
	memcpy(out, h, sizeof(h));
	for (uint8_t i = 0; i < 4u; i++) {
		out[8 + i] = (uint8_t)(s->bytes >> (8u * i));
		out[12 + i] = (uint8_t)(s->hash >> (8u * i));
	}
	memcpy(out + 16, s->head, NAND_SURVEY_HEAD);
	memcpy(out + 24, s->tail, NAND_SURVEY_TAIL);
}

#endif
