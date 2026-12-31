// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Write-only keys over USB (CONFIG_KEYS_WRITE_ONLY, docs/spec/settings-store.md 3.2): what a tool on the host port reads
// of the flash never holds a key. Traffic keys and system secrets of the codeplug settings area read as 0xFF octets in
// an area that still checks, and the settings store (basic privacy keys) and the sector journal read as erased. A tool
// that writes the area back with the 0xFF octets keeps the radio's key
#ifndef RFOUNDRY_KEY_GUARD_H
#define RFOUNDRY_KEY_GUARD_H

#include <stdint.h>
#include <stdbool.h>
#include "config.h"

// Whether n octets are the write-only marker (all 0xFF): no key a radio uses
static inline bool key_guard_hidden(const uint8_t *key, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		if (key[i] != 0xFF) {
			return false;
		}
	}
	return n != 0;
}

#if CONFIG_KEYS_WRITE_ONLY
// len bytes just read from the data flash at addr: the keys among them replaced, before they go to the host
void key_guard_mask(uint32_t addr, uint8_t *buf, uint32_t len);
// A sector (STORAGE_SECTOR bytes) the host is about to commit at addr: in the settings area, each key it left hidden
// takes the stored key of the same identity (system, algorithm, key ID and length), and the area its new CRC. One with
// no such key stays hidden, which the readers take as no key
void key_guard_fill(uint32_t addr, uint8_t *sector);
#endif
#endif
