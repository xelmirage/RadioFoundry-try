// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Close Call / F counter state machine (docs/spec/radio-features.md 2.3): the BK4819-class hardware frequency scan
// captures a carrier in the current receive path, three results within 1 kHz confirm it, then the CSS scan identifies
// the CTCSS/DCS. No hardware and no RTOS here: the radio core (radio_sm.c) starts the scan, reads its result and gives
// the tone scan result to this engine.
#ifndef RADIO_CLOSE_CALL_H
#define RADIO_CLOSE_CALL_H

#include <stdint.h>
#include <stdbool.h>

#define CC_WAIT_MS		210	// the BK4819's 0.2 s scan (REG_32<15:14> = 00), with a little margin
#define CC_HIT_WINDOW_HZ	1000	// a result this close to the last one keeps the hit count
#define CC_HITS			3	// results in a row before the frequency is taken
#define CC_VERIFY_MS		100	// after tuning to a hit, wait this long before reading its level
#define CC_VERIFY_SQUELCH_STEPS	2	// the hit must be this many squelch steps above the radio's setting
#define CC_TONE_SETTLE_MS	500	// the CSS scan needs this long after the retune before its result is trusted
#define CC_TONE_TIMEOUT_MS	16000	// no CTCSS/DCS this long: keep the frequency, no tone
#define CC_TONE_HITS		2	// the same tone (and polarity) in two scans confirms it

// Same values as tone_type_t in hal/hal_radio.h
enum { CC_TONE_NONE, CC_TONE_CTCSS, CC_TONE_DCS, CC_TONE_DCS_INV };

typedef enum { CC_OFF, CC_SEARCH, CC_TONE, CC_DONE, CC_FAILED } cc_phase_t;
typedef enum { CC_ACT_NONE, CC_ACT_SCAN, CC_ACT_TONE, CC_ACT_DONE } cc_act_t;

typedef struct {
	uint8_t type;		// CC_TONE_*
	uint16_t value;		// CTCSS Hz x 10; DCS the 9-bit code
} cc_tone_t;

typedef struct {
	uint8_t phase;		// cc_phase_t
	uint32_t phase_ms;	// when the phase began
	uint32_t last_hz;	// the last scan result
	uint32_t found_hz;	// the confirmed carrier
	uint8_t hits;		// scan results in the window
	uint8_t tone_hits;	// the same tone and polarity in a row
	cc_tone_t last_tone;
	cc_tone_t tone;		// the result: none, CTCSS or DCS
} close_call_t;

void close_call_begin(close_call_t *c, uint32_t now_ms);
void close_call_end(close_call_t *c);
static inline bool close_call_on(const close_call_t *c) { return c->phase == CC_SEARCH || c->phase == CC_TONE; }

// One poll. scan_ready: a new hardware frequency scan result is in hz. tone_ready: the CSS scan found tone. The
// actions: SCAN start another hardware scan; TONE stop the scan, tune to found_hz and poll the tone scan; DONE.
cc_act_t close_call_poll(close_call_t *c, uint32_t now_ms, bool scan_ready, uint32_t hz,
			 bool tone_ready, const cc_tone_t *tone);

// A CSS result as a usable tone: a standard CTCSS tone (within 1 Hz) or a standard DCS code and polarity. False for
// anything else; 134.4 Hz is the DCS bit rate, not a CTCSS tone.
bool close_call_tone_from_ctcss(uint16_t hz_x10, cc_tone_t *out);
bool close_call_tone_from_dcs(uint16_t code, bool inverted, cc_tone_t *out);

#endif
