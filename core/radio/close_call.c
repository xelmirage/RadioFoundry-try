// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Close Call / F counter state machine (close_call.h)
#include <string.h>
#include "radio/close_call.h"
#include "radio/tones.h"
#include "config.h"

#if CONFIG_F_COUNTER

void close_call_begin(close_call_t *c, uint32_t now_ms)
{
	memset(c, 0, sizeof(*c));
	c->phase = CC_SEARCH;
	c->phase_ms = now_ms;
}

void close_call_end(close_call_t *c)
{
	memset(c, 0, sizeof(*c));
	c->phase = CC_OFF;
}

bool close_call_tone_from_ctcss(uint16_t hz_x10, cc_tone_t *out)
{
#if CONFIG_SUBTONE
	uint16_t best = 0, d = 0xFFFF;
	for (uint8_t i = 0; i < TONES_CTCSS_COUNT; i++) {
		uint16_t t = tones_ctcss[i];
		uint16_t diff = t > hz_x10 ? t - hz_x10 : hz_x10 - t;
		if (diff < d) {
			d = diff;
			best = t;
		}
	}
	if (d > 10) {
		return false;	// not within 1 Hz of a standard tone (134.4 Hz is the DCS bit rate)
	}
	out->type = CC_TONE_CTCSS;
	out->value = best;
	return true;
#else
	(void)hz_x10;
	(void)out;
	return false;
#endif
}

bool close_call_tone_from_dcs(uint16_t code, bool inverted, cc_tone_t *out)
{
#if CONFIG_SUBTONE
	subtone_t t = { (uint8_t)(inverted ? TONE_DCS_INV : TONE_DCS), code };
	if (!tones_standard(&t)) {
		return false;
	}
	out->type = inverted ? CC_TONE_DCS_INV : CC_TONE_DCS;
	out->value = code;
	return true;
#else
	(void)code;
	(void)inverted;
	(void)out;
	return false;
#endif
}

static uint32_t distance(uint32_t a, uint32_t b)
{
	return a > b ? a - b : b - a;
}

cc_act_t close_call_poll(close_call_t *c, uint32_t now_ms, bool scan_ready, uint32_t hz,
			 bool tone_ready, const cc_tone_t *tone)
{
	switch (c->phase) {
	case CC_SEARCH:
		if (!scan_ready) {
			return CC_ACT_NONE;
		}
		if (c->hits != 0 && distance(hz, c->last_hz) < CC_HIT_WINDOW_HZ) {
			c->hits++;
		} else {
			c->hits = 1;
		}
		c->last_hz = hz;
		if (c->hits >= CC_HITS) {
			c->found_hz = hz;
			c->phase = CC_TONE;
			c->phase_ms = now_ms;
			return CC_ACT_TONE;
		}
		return CC_ACT_SCAN;
	case CC_TONE:
		if (now_ms - c->phase_ms < CC_TONE_SETTLE_MS) {
			return CC_ACT_NONE;	// the CSS scan is still settling after the retune
		}
		if (tone_ready && tone != NULL && tone->type != CC_TONE_NONE) {
			if (c->tone_hits != 0 && c->last_tone.type == tone->type &&
			    c->last_tone.value == tone->value) {
				c->tone_hits++;
			} else {
				c->tone_hits = 1;
			}
			c->last_tone = *tone;
			if (c->tone_hits < CC_TONE_HITS) {
				return CC_ACT_NONE;
			}
			c->tone = *tone;
			c->phase = CC_DONE;
			return CC_ACT_DONE;
		}
		if (now_ms - c->phase_ms >= CC_TONE_TIMEOUT_MS) {
			c->tone.type = CC_TONE_NONE;
			c->tone.value = 0;
			c->phase = CC_DONE;
			return CC_ACT_DONE;
		}
		return CC_ACT_NONE;
	default:
		return CC_ACT_NONE;
	}
}

#endif
