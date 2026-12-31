// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The nearby scan's list (CONFIG_NEARBY; docs/spec/radio-features.md): the channels with a location stored in the
// codeplug that are closest to us, nearest first. The UI task builds it, at the start and again as we move, a block of
// records a tick; the radio core (radio_sm.c) takes the finished list as a zone and scans it like any other.
//
// Two lists: the one the radio reads and the one being built. They trade places only when a build is done, which takes
// a move of NEARBY_MOVE_M in between, so the radio's copy (a few microseconds at its higher priority) needs no lock
#ifndef RADIO_NEARBY_H
#define RADIO_NEARBY_H

#include <stdbool.h>
#include <stdint.h>
#include "codeplug/codeplug.h"

#define NEARBY_MAX		16u	// channels scanned
#define NEARBY_MOVE_M		1000u	// pick them again after moving this far

typedef struct {
	uint8_t count;
	uint16_t channel[NEARBY_MAX];	// codeplug channel numbers, nearest first
	uint32_t meters[NEARBY_MAX];
} nearby_list_t;

typedef enum { NEARBY_OK, NEARBY_NO_POSITION, NEARBY_NO_CHANNELS } nearby_start_t;

// Build a list now, in one go, for a scan about to start. NEARBY_OK: nearby_list has it
nearby_start_t nearby_start(uint32_t now_ms);
// Every UI tick. scanning: a nearby scan runs, so the list follows us
void nearby_tick(bool scanning, uint32_t now_ms);
// The last finished list, and its number: another number, another list
const nearby_list_t *nearby_list(void);
uint8_t nearby_serial(void);
// The zone line for a channel this far away: "Nearby 12.3km" (16 characters at most)
void nearby_name(uint32_t meters, char out[CODEPLUG_NAME_LEN + 1]);

#endif
