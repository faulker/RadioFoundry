// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// AT-D878UVII Plus DMR baseband: the SCT3258 on its host port (boards/anytone_family/hpi_gpio.c) and the shared driver
// (drivers/modem/sct, docs/spec/modem-sct.md), booted with RadioFoundry's own boot block. The FM audio goes through the
// baseband too, in its analog mode (analog_step). The boot takes seconds and runs in the modem task
#include <stddef.h>
#include "d878uv.h"
#include "config.h"
#if CONFIG_DMR	// the whole file
#include "../anytone_family/hpi_gpio.h"
#include "mic878.h"
#include "hal_time.h"
#include "modem/sct/sct_host.h"
#include "modem/sct/sct_dmr.h"
#include "modem/sct/sct_pkt.h"
#include "modem/sct/sct_board.h"
#include "modem/sct/sct3258_boot.h"
#include "modem/sct/sct_ident.h"
#include "FreeRTOS.h"
#include "task.h"
#include "app/rtos_static.h"

// Words. The deepest chain is a scan start's replay down to the host port (make stack-check)
#define MODEM_TASK_STACK	384
#define MODEM_TASK_PRIORITY	(configMAX_PRIORITIES - 1)
#define MODEM_POLL_MS		2
#define BOOT_TIMEOUT_MS		5000	// the chip answered about 5 s after the block at the pin probe's pace

// The voice set-up: the codec is a TLV320AIC3204, the vocoder AMBE+2. The levels are the family's factory defaults:
// this radio's calibration bytes for them aren't identified yet (docs/testing/d878uv-bringup.md)
#define VOICE_CODEC		1
#define VOICE_VOCODER		4
#define MIC_GAIN		MIC878_AGC_MAX
static const sct_codec_write_t codec_writes[] = {
	{ 1, 0x12, 0x08 },
	{ 1, 0x13, 0x04 },
	{ 1, 0x3C, 0x14 },
	{ 1, 0x10, 0x14 },
	{ 1, 0x34, 0x80 },
	{ 0, 0x56, 0x80 | MIC_GAIN },
	{ 0, 0x58, MIC_GAIN },
	// The right channel's input: IN2R alone, the AT1846S's audio (the received 4FSK; the baseband's own set-up mixes
	// more in, and the speaker fed back into it, session 45). The microphone is the left channel's: IN1L (0x34) under
	// the AGC (0x56, 0x58), on while transmitting by the AT1846S's GPIO3 (rf_gpio.h; 2026-12-03)
	{ 1, 0x37, 0x10 },
	// ... and the negative input the common mode only: the microphone fed back through it in FM (session 47)
	{ 1, 0x39, 0x40 },
};
// The digital mode speaker and microphone gains (Q16.11, 2048 = 0 dB): factory defaults
static const uint8_t spk_gain[2] = { 0x05, 0x46 };
static const uint8_t mic_gain[2] = { 0x07, 0xD0 };

static const sct_field_t voice_fields[] = {
	{ SCT_F_DIGI_SPK_GAIN, sizeof(spk_gain), spk_gain },
	{ SCT_F_DIGI_MIC_GAIN, sizeof(mic_gain), mic_gain },
};

static const sct_voice_t voice = {
	.codec = VOICE_CODEC,
	.vocoder = VOICE_VOCODER,
	.fields = voice_fields,
	.field_count = sizeof(voice_fields) / sizeof(voice_fields[0]),
	.codec_writes = codec_writes,
	.codec_count = sizeof(codec_writes) / sizeof(codec_writes[0]),
};

// The DMR start's own fields: DMR_OFFSET (factory default), the squelch's fixed levels and the demodulator's auto
// calibration, as the family's other board sends them
static const uint8_t dmr_offset[8] = { 0x00, 0x82, 0x02, 0xD0, 0x02, 0xD0, 0x02, 0xD0 };
static const uint8_t sq_level[12] = { 0x00, 0x02, 0x00, 0x3C, 0x17, 0x70, 0x15, 0x7C, 0x17, 0x70, 0x15, 0x7C };
static const uint8_t demod_gain[2] = { 0x00, 0x00 };

static const sct_field_t start_fields[] = {
	{ SCT_F_DMR_OFFSET, sizeof(dmr_offset), dmr_offset },
	{ SCT_F_SQ_LEVEL, sizeof(sq_level), sq_level },
	{ SCT_F_DEMOD_GAIN, sizeof(demod_gain), demod_gain },
};

static sct_rx_t rx;

static void modem_reset(void *ctx);

static const sct_host_t host = {
	.write = hpi_gpio_write,
	.read = hpi_gpio_read,
	.reset = modem_reset,
	.delay_ms = hal_delay_ms,
	.now_ms = hal_millis,
	.boot = SCT_BOOT_BLOCK,
	.boot_block = sct3258_dmr_boot,
	.voice = &voice,
};

static sct_link_t chip_link = { .host = &host, .rx = &rx };

// DMR_CALL_OPTION and REPORT_FIELD as the family's other board: the chip's own squelch off, so the board's carrier
// reading (d878uv_modem_carrier) starts the sync search; four good CACH, two LC header repeats; every idle frame, CSBK,
// LC header and terminator reported. CARRIER_READY says ready with the phase reversed (D878UV_CR_READY, measured)
// Transmit: the modulator's gain, from the radio's calibration at the transmit frequency (cal878_mod_gain), and the
// modulation output's timing (MODOUT_CONFIG byte 0 the LOR/LOL delay), sent before each transmission. Without a
// calibration, the family's other board's gains
static const uint16_t mod_gain_default[2] = { 0x2475u, 0x0C60u };	// VHF, UHF
static uint8_t mod_gain[2];
static volatile uint16_t mod_gain_override;	// the bench's search (chip 10 reg 0), 0 = the default

void d878uv_mod_gain_set(uint16_t g)
{
	mod_gain_override = g;
}

uint16_t d878uv_mod_gain_get(void)
{
	uint32_t hz = d878uv_tx_hz();
	uint16_t g = mod_gain_override != 0 ? mod_gain_override : cal878_mod_gain(d878uv_cal(), hz);
	return g != 0 ? g : mod_gain_default[hz >= 300000000u ? 1 : 0];
}
static const uint8_t modout_config[5] = { 0xEB, 0x10, 0x00, 0x00, 0x00 };
static const sct_field_t tx_fields[] = {
	{ SCT_F_MOD_GAIN, sizeof(mod_gain), mod_gain },
	{ SCT_F_MODOUT_CONFIG, sizeof(modout_config), modout_config },
};

// The microphone (transmit plan Task 6): the shared set-up's left input (IN1L) under its AGC, switched on while
// transmitting by the AT1846S's GPIO3 (rf_gpio.h); normal builds write nothing to the codec around a transmission. The
// bench runner (D878UV_BENCH_STEPS, docs/testing/bench-runner.md) sends a step's codec writes at the start of each DMR
// transmission (the start is where the engine sends codec_tx): the list padded by repeating its last write
#if D878UV_BENCH_STEPS
#define BENCH_CODEC_MAX	12
static sct_codec_write_t bench_codec[BENCH_CODEC_MAX] = { { 1, 0x34, 0x80 } };
void d878uv_bench_codec(const sct_codec_write_t *w, uint8_t n)
{
	sct_codec_write_t last = { 1, 0x34, 0x80 };	// the shared set-up's left input: harmless when a step has none
	for (uint8_t i = 0; i < BENCH_CODEC_MAX; i++) {
		if (i < n) {
			last = w[i];
		}
		bench_codec[i] = last;
	}
}
#endif

#if !D878UV_BENCH_STEPS
// At each DMR transmission start: the AGC's highest gain, from the Mic gain setting (mic878.h)
static sct_codec_write_t tx_mic = { 0, 0x58, MIC_GAIN };
#endif

// hal_radio_t.mic_gain's DMR half: a byte store, taken by the next transmission. The bench runner has its own writes
void d878uv_modem_mic_gain(int8_t db)
{
#if D878UV_BENCH_STEPS
	(void)db;
#else
	tx_mic.value = mic878_agc_max(db);
#endif
}

static uint8_t port_tx_fields(const sct_field_t **fields, void *ctx)
{
	(void)ctx;
	uint16_t g = d878uv_mod_gain_get();
	mod_gain[0] = (uint8_t)(g >> 8);
	mod_gain[1] = (uint8_t)g;
	*fields = tx_fields;
	return sizeof(tx_fields) / sizeof(tx_fields[0]);
}

static const sct_dmr_port_t port = {
	.send = sct_board_send,
	.call_option = { 0x01, 0x40, 0x42, 0x4F, 0x08 },
	.report_field = 0xFF,
	.rx_ready = D878UV_CR_READY,
	.rx_settle_ms = 14,
	.burst_edges = d878uv_burst_edges,
	// Measured off air (docs/testing/d878uv-bringup.md): at 30 and 40 ms every frame in place after the chip's seven, at 20
	// and less the voice came out of order for the whole over, at 50 and more one frame could be lost
	.vf_prime_ms = 35,
	.vf_skip = 7,
	.tx_fields = port_tx_fields,
#if D878UV_BENCH_STEPS
	.codec_tx = bench_codec,
	.codec_tx_count = BENCH_CODEC_MAX,
#else
	.codec_tx = &tx_mic,
	.codec_tx_count = 1,
	.codec_rx = &tx_mic,	// the engine writes one after each transmission: the same, nothing to undo
#endif
	.start_fields = start_fields,
	.start_count = sizeof(start_fields) / sizeof(start_fields[0]),
	.ready = sct_board_ready,
	.lock = sct_board_lock,
	.unlock = sct_board_unlock,
};

// The baseband's analog mode (FM through the baseband: the Packet Interface document's analog voice call, its 2.5.3):
// the radio asks for it (d878uv_modem_analog), the modem task sets it one field at a time without waiting (analog_step),
// so the radio task never waits on the chip. The field slot is shared (sct_board_slot_take)
static volatile int8_t analog_want = -1;	// -1 nothing asked yet; 0 DMR; 1 FM
static int8_t analog_have = -1;			// -1 unknown (each boot)

// The set-up's fields: FM the analog vocoder (16), analog process mode (128), work mode receive, carrier ready 1 (its
// "reversed phase" value doesn't apply in analog); DMR AMBE+2 (4) and layer 2 (2), the DMR engine's start sets the rest.
// The AnyTone's FM audio goes this way: the AT1846S's audio into the codec's IN2R, the baseband's analog processing
// (de-emphasis, its filters), the codec's HPL, PE0 (owner, 2026-12-02: voice; with the baseband idle, nothing)
typedef struct {
	uint8_t id, n;
	uint8_t d[12];
	uint16_t wait_ms;
	uint8_t type;		// the packet TYPE (0 control)
} analog_field_t;

static const analog_field_t analog_fm[] = {
	{ 0x10, 1, { 16 }, 3500, SCT_TYPE_CONTROL },		// VOCODER_SEL: up to 3 s to answer (modem-sct.md 2)
	{ 0x1A, 1, { 128 }, SCT_FIELD_WAIT_MS, SCT_TYPE_CONTROL },	// PROCESS_MODE
	{ 0x18, 3, { 0x01, 0x00, 0x00 }, SCT_FIELD_WAIT_MS, SCT_TYPE_CONTROL },	// WORK_MODE receive
	{ 0x19, 1, { 1 }, SCT_FIELD_WAIT_MS, SCT_TYPE_CONTROL },	// CARRIER_READY
};
static const analog_field_t analog_dmr[] = {
	{ 0x10, 1, { 4 }, 3500, SCT_TYPE_CONTROL },
	{ 0x1A, 1, { 2 }, SCT_FIELD_WAIT_MS, SCT_TYPE_CONTROL },
};
// FM transmit doesn't use the baseband on this radio: the AT1846S modulates from its own microphone input (rf_fm_tx.h).
// The baseband's documented analog transmit (the Packet Interface's 2.5.3.2, with every option it lists) took its
// fields and put nothing on the carrier, its own test tones neither (session 55)
// The analog set-up's record for the debug link (diag): per list switch, how far it got and how the last field ended
static struct {
	uint8_t list_id;	// the list last run: 0 DMR, 1 FM receive
	uint8_t done;		// fields answered in it
	int8_t last;		// the last field's end: 1 answered, 0 timed out, -1 refused
	uint8_t last_id;	// its ID
	uint16_t runs;
} arec;

#define ANALOG_RETRY_MS	500u
static struct {
	const analog_field_t *list;
	uint8_t count, i;
	int8_t target;
	bool busy;		// a field is out and the field slot held
	uint32_t at, next_ms;
} as;

static bool analog_begin(uint32_t now)
{
	const analog_field_t *f = &as.list[as.i];
	if (!sct_dmr_field_begin(f->type, f->id, f->d, f->n, false)) {
		return false;	// the engine has a packet of its own out: next pass
	}
	as.at = now;
	as.busy = true;
	return true;
}

static void analog_release(uint32_t now, bool done)
{
	as.busy = false;
	sct_board_slot_give();
	if (done) {
		analog_have = as.target;
	} else {
		as.next_ms = now + ANALOG_RETRY_MS;
	}
}

static void analog_step(void)
{
	uint32_t now = hal_millis();

	if (!as.busy) {
		int8_t want = analog_want;
		if (want < 0 || want == analog_have || (int32_t)(now - as.next_ms) < 0 ||
		    !sct_board_slot_take()) {
			return;
		}
		as.target = want;
		arec.runs++;
		arec.done = 0;
		arec.list_id = (uint8_t)want;
		if (want == 1) {
			as.list = analog_fm;
			as.count = (uint8_t)(sizeof(analog_fm) / sizeof(analog_fm[0]));
		} else {
			as.list = analog_dmr;
			as.count = (uint8_t)(sizeof(analog_dmr) / sizeof(analog_dmr[0]));
		}
		as.i = 0;
		if (!analog_begin(now)) {
			analog_release(now, false);
		}
		return;
	}
	uint8_t got;
	int r = sct_dmr_field_poll(NULL, 0, &got);
	if (r == 0) {
		if (now - as.at >= as.list[as.i].wait_ms) {
			arec.last = 0;
			arec.last_id = as.list[as.i].id;
			sct_dmr_field_cancel();
			analog_release(now, false);
		}
		return;
	}
	arec.last = r < 0 ? -1 : 1;
	arec.last_id = as.list[as.i].id;
	if (r < 0) {
		analog_release(now, false);
		return;
	}
	arec.done++;
	if (++as.i >= as.count) {
		analog_release(now, true);
	} else if (!analog_begin(now)) {
		sct_dmr_field_cancel();
		analog_release(now, false);
	}
}

// The radio's mode: FM (on) puts the baseband in analog receive, DMR takes it back out. Doesn't wait
void d878uv_modem_analog(bool on)
{
	analog_want = on ? 1 : 0;
}

void d878uv_modem_analog_rec(uint8_t *have, uint8_t *list, uint8_t *done, int8_t *last, uint8_t *last_id, uint16_t *runs)
{
	*have = (uint8_t)analog_have;
	*list = arec.list_id;
	*done = arec.done;
	*last = arec.last;
	*last_id = arec.last_id;
	*runs = arec.runs;
}

// The speaker level (volume.h): the radio task gives it, the modem task sends each register as a field, so the codec's
// answer is seen, and sends it again until it is taken: a write sent once could be lost while the knob turned, and the
// speaker stayed loud at 0 (heard on a radio). The DAC first, so a step up from mute starts at its own level
#define VOL_ANSWER_MS	50u
#define VOL_RETRY_MS	100u	// after the first failure
#define VOL_SLOW_MS	1000u	// after more in a row: three unanswered requests restart the chip (sct_health.h)
enum { VOL_DAC, VOL_HPL, VOL_REGS };
static const struct { uint8_t page, reg; } vol_regs[VOL_REGS] = { { 0, 0x41 }, { 1, 0x10 } };
static volatile uint16_t vol_want;	// VOL_DAC's value << 8 | VOL_HPL's: one store, read whole
static volatile bool vol_given;
static struct {
	int16_t have[VOL_REGS];		// what the codec took; -1 unknown
	uint8_t which, value;
	uint8_t fails;			// in a row
	bool busy;			// a write is out and the field slot held
	uint32_t at;
	uint16_t failed;
} vs = { .have = { 0, -1 } };

void d878uv_modem_volume(vol_codec_t v)
{
	vol_want = (uint16_t)(v.dac << 8 | v.hpl);
	vol_given = true;
}

void d878uv_modem_volume_rec(vol_codec_t *have, uint16_t *failed)
{
	have->dac = (uint8_t)vs.have[VOL_DAC];
	have->hpl = (uint8_t)vs.have[VOL_HPL];
	*failed = vs.failed;
}

static void volume_end(bool taken, uint32_t now)
{
	vs.busy = false;
	vs.at = now;
	vs.have[vs.which] = taken ? vs.value : -1;
	vs.fails = taken ? 0 : vs.fails == 0 ? 1 : 2;
	vs.failed = (uint16_t)(vs.failed + (taken ? 0u : 1u));
	sct_board_slot_give();
}

static void volume_step(void)
{
	const uint32_t now = hal_millis();

	if (vs.busy) {
		uint8_t got;
		int r = sct_dmr_field_poll(NULL, 0, &got);
		if (r != 0) {
			volume_end(r > 0, now);
		} else if (now - vs.at >= VOL_ANSWER_MS) {
			sct_dmr_field_cancel();
			volume_end(false, now);
		}
		return;
	}
	const uint16_t want = vol_want;
	const uint8_t value[VOL_REGS] = { (uint8_t)(want >> 8), (uint8_t)want };
	const uint8_t w = vs.have[VOL_DAC] != value[VOL_DAC] ? VOL_DAC : VOL_HPL;
	const uint32_t wait = vs.fails == 0 ? 0 : vs.fails == 1 ? VOL_RETRY_MS : VOL_SLOW_MS;
	if (!vol_given || vs.have[w] == value[w] || now - vs.at < wait || !sct_board_slot_take()) {
		return;
	}
	// The codec-bypass body: 00 page register value 00 00 (modem-sct.md 3)
	const uint8_t body[5] = { vol_regs[w].page, vol_regs[w].reg, value[w], 0, 0 };
	if (!sct_dmr_field_begin(SCT_TYPE_CODEC, 0, body, sizeof(body), false)) {
		sct_board_slot_give();	// the engine has a packet of its own out: next pass
		return;
	}
	vs.which = w;
	vs.value = value[w];
	vs.at = now;
	vs.busy = true;
}

static void poll_post(void)
{
	analog_step();
	volume_step();
}

// Every boot starts here, on the modem task: the chip forgets its analog mode and the codec's volume
static void modem_reset(void *ctx)
{
	if (vs.busy) {
		sct_dmr_field_cancel();
		volume_end(false, hal_millis());
	}
	vs.have[VOL_DAC] = 0;	// the codec's default
	vs.have[VOL_HPL] = -1;	// the baseband's set-up writes the factory level
	vs.fails = 0;
	if (as.busy) {
		sct_dmr_field_cancel();
		analog_release(hal_millis(), false);
	}
	analog_have = -1;
	hpi_gpio_reset(ctx);
}

static const sct_board_t sct = {
	.link = &chip_link,
	.port = &port,
	.ident = "sct3258-",
	.boot_timeout_ms = BOOT_TIMEOUT_MS,
	.poll_ms = MODEM_POLL_MS,
	.poll_post = poll_post,
};

void d878uv_modem_init(void)
{
	sct_board_init(&sct);
	RTOS_TASK(sct_board_task, "modem", MODEM_TASK_STACK, NULL, MODEM_TASK_PRIORITY, NULL);
}

// A codec register write through the chip: false while it isn't running
bool d878uv_modem_codec_write(uint8_t page, uint8_t reg, uint8_t value)
{
	uint8_t p[SCT_CODEC_PKT_BYTES];
	const sct_codec_write_t w = { page, reg, value };

	sct_pkt_codec(p, &w);
	sct_board_lock(NULL);
	bool ok = sct_board_send(p, sizeof(p), NULL);
	sct_board_unlock(NULL);
	return ok;
}

#endif	// CONFIG_DMR
