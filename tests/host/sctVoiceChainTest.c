// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// An encrypted over end to end on a baseband with its own vocoder: the DMR call stack, the SCT driver and a fake chip
// whose encoder works in real time and starts late. The frames that reach the modulator must be in the places they
// were encrypted for: an AES receiver's keystream is per frame, so one frame too many makes the rest noise
#include <stdio.h>
#include <string.h>
#include "hal_dmr_modem.h"
#include "dmr/call/dmr_call.h"
#include "modem/sct/sct_dmr.h"
#include "modem/sct/sct_pkt.h"

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define TAG	0xA5	// marks a frame the crypt hook has seen

void dlog(const char *fmt, ...) { (void)fmt; }

static uint32_t now, chip_delay;	// from a frame to its burst on air: 124-174 ms measured
static struct {
	bool ack_mode, ack_frame;	// answers the chip owes
	uint32_t ack_ms, start_ms;	// when a frame came; the transmission's start
	bool tx;
	int frames, misplaced, clear;	// voice frames given to the modulator, out of place, never encrypted
	int voice;			// ... of them from the encoder
	int skip;			// places the chip fills itself
	uint32_t sent, edges, air_ms, prime_ms;	// frames from us; the burst line, its first rise; the first block
} chip;

// The chip's side of the link: notes what it has to answer and checks the modulator's frames
static bool chip_take(const uint8_t *buf, uint16_t len, void *ctx)
{
	(void)ctx;
	uint8_t type = buf[5], id = buf[6];

	if (type == SCT_TYPE_DMR && id == 0x43) {
		if (chip.sent++ == 0)
			chip.air_ms = now + chip_delay;
		chip.ack_frame = true;
		chip.ack_ms = now + 2;
	}
	for (uint16_t at = 6; at + 2u <= len && id == SCT_F_WORK_MODE; at = len)
		chip.ack_mode = true;
	if (type == SCT_TYPE_CONTROL && id == SCT_F_CHAN_D && buf[7] == 36)
		for (int f = 0; f < 4; f++, chip.frames++) {
			if (chip.frames == 0)
				chip.prime_ms = now;
			const uint8_t *d = &buf[8 + 9 * f];

			if (d[0] != TAG)
				chip.clear++;
			else if ((d[1] << 8 | d[2]) != chip.frames + chip.skip)
				chip.misplaced++;
			else if (d[3] != 0)
				chip.voice++;
		}
	return true;
}

// A packet from the chip
static void chip_say(uint8_t type, const uint8_t *body, uint8_t n)
{
	uint8_t p[SCT_PKT_MAX] = { 0x84, 0xA9, 0x61, 0x00, n, type };

	memcpy(&p[6], body, n);
	sct_dmr_packet(p, (uint16_t)(6 + n), now);
}

static bool yes(void *ctx) { (void)ctx; return true; }
static void none(void *ctx) { (void)ctx; }

static uint32_t edges(void) { return chip.edges; }

static const sct_dmr_port_t port = { .send = chip_take, .call_option = { 0x01, 0x40, 0x42, 0x4F, 0x08 },
				     .ready = yes, .lock = none, .unlock = none };
// A board that times the blocks by the burst line
static const sct_dmr_port_t timed = { .send = chip_take, .call_option = { 0x01, 0x40, 0x42, 0x4F, 0x08 },
				      .ready = yes, .lock = none, .unlock = none, .burst_edges = edges,
				      .vf_prime_ms = 35, .vf_skip = 7 };

// Stands for the cipher: writes each frame's place in the call, and whether the encoder made it
static bool mark(uint8_t v[DMR_VOICE_BYTES], const struct dmr_crypt_pos *pos, bool tx, void *ctx)
{
	(void)tx;
	(void)ctx;
	for (int f = 0; f < 3; f++) {
		int place = (int)(pos->superframe * 18u) + pos->voice_index * 3 + f;
		uint8_t enc = v[9 * f] == 0x77;

		v[9 * f] = TAG;
		v[9 * f + 1] = (uint8_t)(place >> 8);
		v[9 * f + 2] = (uint8_t)place;
		v[9 * f + 3] = enc;
	}
	return true;
}

static uint32_t new_mi(uint32_t now_ms, void *ctx)
{
	(void)ctx;
	return now_ms | 1u;
}

static bool enc_next(uint8_t v[DMR_AMBE_FRAME_BYTES], void *ctx)
{
	(void)ctx;
	return sct_dmr_modem.rec_frame(v);
}

static const dmr_voice_source_t source = { .next = enc_next };
static const dmr_voice_sink_t sink;

static void step(void)
{
	static const uint8_t mode_ok[] = { SCT_F_WORK_MODE, SCT_ACK_OK }, frame_ok[] = { 0x43, 0x00 };

	now++;
	if (chip.sent != 0 && (int32_t)(now - chip.air_ms) >= 0 && (now - chip.air_ms) % 30 == 0)
		chip.edges++;	// a burst is 30 ms on, 30 ms off
	if (chip.ack_mode) {
		chip.ack_mode = false;
		chip_say(SCT_TYPE_CONTROL, mode_ok, sizeof(mode_ok));
	}
	if (chip.ack_frame && (int32_t)(now - chip.ack_ms) >= 0) {
		chip.ack_frame = false;
		chip_say(SCT_TYPE_DMR, frame_ok, sizeof(frame_ok));
	}
	if (now % 2 == 0)
		sct_dmr_poll(now);
	dmr_call_poll(now);
}

// An over whose encoder gives its first block of four frames lag ms after the key-up, then one each 80 ms
static void over(const sct_dmr_port_t *p, uint32_t lag)
{
	static const uint8_t start_ok[] = { SCT_F_DMR_CALL_SLOT, SCT_ACK_OK };
	dmr_call_config_t c;
	sct_dmr_stats_t st0, st;
	uint8_t block[38] = { SCT_F_CHAN_D, 36 };

	memset(&block[2], 0x77, 36);
	memset(&chip, 0, sizeof(chip));
	now = 1000;
	chip.skip = p->vf_skip;
	sct_dmr_init(p);
	dmr_call_init(&sct_dmr_modem);
	dmr_call_set_voice(&sink, &source);
	dmr_call_config_default(&c);
	c.own_id = 1234567;
	c.cc = c.ts = 1;
	c.talk_target.id = 9;
	c.access = DMR_ACCESS_IMPOLITE;
	c.tx_fid = 0x10;
	c.tx_svc = DMR_SVC_PRIVACY;
	c.crypt = mark;
	c.crypt_mi = new_mi;
	c.tx_crypt_alg = 0x25;
	c.tx_crypt_key_id = 1;
	c.tx_ahead = HAL_VF_TX_AHEAD;
	c.tx_keep = HAL_VF_TX_KEEP;
	dmr_call_configure(&c);
	CHECK(dmr_call_start());
	sct_dmr_modem.voice_frames(HAL_VF_CODEC);
	step();
	chip_say(SCT_TYPE_DMR, start_ok, sizeof(start_ok));
	for (int i = 0; i < 200; i++)
		step();
	sct_dmr_get_stats(&st0);
	dmr_call_ptt(true);
	uint32_t key = now;
	while (now - key < 4000) {
		if (now - key >= lag && (now - key - lag) % 80 == 0)
			chip_say(0x20, block, sizeof(block));
		step();
	}
	sct_dmr_get_stats(&st);
	if (chip.misplaced || chip.clear || chip.frames < 150 || chip.voice < 130)
		printf("# encoder %u ms late: %d frames, %d out of place, %d never encrypted, %d of voice\n", (unsigned)lag,
		       chip.frames, chip.misplaced, chip.clear, chip.voice);
	CHECK(chip.frames >= 150 && chip.misplaced == 0 && chip.clear == 0);
	CHECK(chip.voice >= 130);	// and it is the voice, not silence in good order
	CHECK(st.vf_tx_short == st0.vf_tx_short && st.rec_lost - st0.rec_lost <= 24);
	// The fifth burst is the voice's first (three headers, the PI header): the blocks went 35 ms after it rose, the
	// time measured. Counted from the burst before, the radio's voice was 8 places off
	if (p->vf_prime_ms != 0) {
		int32_t late = (int32_t)(chip.prime_ms - chip.air_ms) - 240;

		CHECK(late >= 35 && late <= 40);
	}
	dmr_call_stop();
}

int main(void)
{
	for (uint32_t lag = 80; lag <= 480; lag += 10)
		over(&port, lag);
	for (chip_delay = 110; chip_delay <= 180; chip_delay += 7)
		for (uint32_t lag = 80; lag <= 480; lag += 20)
			over(&timed, lag);
	printf("sctVoiceChainTest: %d checks, %d failures\n", checks, failures);
	return failures != 0;
}
