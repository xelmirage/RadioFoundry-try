// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The Close Call / F counter state machine: three stable hardware scan results, then the CTCSS/DCS confirmation and
// the tone timeout (core/radio/close_call.c)
#include <stdio.h>
#include "radio/close_call.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static cc_tone_t t(uint8_t type, uint16_t value)
{
	cc_tone_t x = { type, value };
	return x;
}

// Three results inside the 1 kHz window confirm the frequency
static void test_stable(void)
{
	close_call_t c;
	close_call_begin(&c, 0);
	CHECK(c.phase == CC_SEARCH && close_call_on(&c));
	CHECK(close_call_poll(&c, 10, false, 0, false, NULL) == CC_ACT_NONE);
	CHECK(close_call_poll(&c, 210, true, 409887500u, false, NULL) == CC_ACT_SCAN);
	CHECK(close_call_poll(&c, 420, true, 409887600u, false, NULL) == CC_ACT_SCAN);
	CHECK(close_call_poll(&c, 630, true, 409887400u, false, NULL) == CC_ACT_TONE);
	CHECK(c.found_hz == 409887400u && c.phase == CC_TONE);

	cc_tone_t tone = t(CC_TONE_CTCSS, 1000);
	uint32_t t0 = c.phase_ms;
	CHECK(close_call_poll(&c, t0 + 600u, false, 0, true, &tone) == CC_ACT_NONE);
	CHECK(close_call_poll(&c, t0 + 625u, false, 0, true, &tone) == CC_ACT_DONE);
	CHECK(c.phase == CC_DONE && c.tone.type == CC_TONE_CTCSS && c.tone.value == 1000);
	CHECK(!close_call_on(&c));
}

// A result outside the window starts the count again
static void test_unstable(void)
{
	close_call_t c;
	close_call_begin(&c, 0);
	CHECK(close_call_poll(&c, 210, true, 145000000u, false, NULL) == CC_ACT_SCAN);
	CHECK(close_call_poll(&c, 420, true, 146500000u, false, NULL) == CC_ACT_SCAN);	// 1.5 MHz away
	CHECK(c.hits == 1);
	CHECK(close_call_poll(&c, 630, true, 146500100u, false, NULL) == CC_ACT_SCAN);
	CHECK(close_call_poll(&c, 840, true, 146500200u, false, NULL) == CC_ACT_TONE);
	CHECK(c.found_hz == 146500200u);
}

// Any tone needs two equal results; another tone or polarity starts the count again
static void test_tone_rules(void)
{
	close_call_t c;
	close_call_begin(&c, 0);
	for (int i = 0; i < 3; i++) {
		close_call_poll(&c, 210u * (uint32_t)(i + 1), true, 409887500u, false, NULL);
	}
	cc_tone_t dcs = t(CC_TONE_DCS, 0x146);	// 506 octal
	uint32_t t0 = c.phase_ms;
	CHECK(close_call_poll(&c, t0 + 600u, false, 0, true, &dcs) == CC_ACT_NONE);
	CHECK(close_call_poll(&c, t0 + 625u, false, 0, true, &dcs) == CC_ACT_DONE);
	CHECK(c.tone.type == CC_TONE_DCS && c.tone.value == 0x146);

	close_call_begin(&c, 0);
	for (int i = 0; i < 3; i++) {
		close_call_poll(&c, 210u * (uint32_t)(i + 1), true, 409887500u, false, NULL);
	}
	cc_tone_t a = t(CC_TONE_CTCSS, 885);
	cc_tone_t b = t(CC_TONE_CTCSS, 1000);
	t0 = c.phase_ms;
	CHECK(close_call_poll(&c, t0 + 600u, false, 0, true, &a) == CC_ACT_NONE);
	CHECK(c.tone_hits == 1);
	CHECK(close_call_poll(&c, t0 + 625u, false, 0, true, &b) == CC_ACT_NONE);	// another tone: start again
	CHECK(c.tone_hits == 1);
	CHECK(close_call_poll(&c, t0 + 650u, false, 0, true, &b) == CC_ACT_DONE);
	CHECK(c.tone.value == 1000);
}

// The CSS scan can report a valid-looking word before it has locked (a transient 073I while the source sends 506N).
// The tone phase must settle, and a DCS code needs two equal results, as CTCSS does.
static void test_dcs_settle_and_confirm(void)
{
	close_call_t c;
	close_call_begin(&c, 0);
	for (int i = 1; i <= 3; i++) {
		close_call_poll(&c, 210u * (uint32_t)i, true, 409887500u, false, NULL);
	}
	uint32_t t0 = c.phase_ms;	// tone phase starts when the third frequency hit is taken
	cc_tone_t transient = t(CC_TONE_DCS_INV, 0x3B);	// 073 octal, the wrong word the radio reported
	CHECK(close_call_poll(&c, t0 + 100u, false, 0, true, &transient) == CC_ACT_NONE);
	cc_tone_t wanted = t(CC_TONE_DCS, 0x146);	// 506 octal
	CHECK(close_call_poll(&c, t0 + 600u, false, 0, true, &wanted) == CC_ACT_NONE);
	CHECK(close_call_poll(&c, t0 + 625u, false, 0, true, &wanted) == CC_ACT_DONE);
	CHECK(c.tone.type == CC_TONE_DCS && c.tone.value == 0x146);
}

// Only standard tones/codes are usable; 134.4 Hz is the DCS bit rate, not a CTCSS tone
static void test_tone_filter(void)
{
	cc_tone_t out;
	CHECK(close_call_tone_from_ctcss(885, &out) && out.type == CC_TONE_CTCSS && out.value == 885);
	CHECK(close_call_tone_from_ctcss(1000, &out) && out.value == 1000);
	CHECK(!close_call_tone_from_ctcss(1344, &out));
	CHECK(close_call_tone_from_dcs(0x146, false, &out) && out.type == CC_TONE_DCS && out.value == 0x146);
	CHECK(close_call_tone_from_dcs(0x146, true, &out) && out.type == CC_TONE_DCS_INV);
	CHECK(!close_call_tone_from_dcs(0x2E, false, &out));	// 056 octal, not standard
}

// No tone: keep the frequency and finish at the timeout
static void test_timeout(void)
{
	close_call_t c;
	close_call_begin(&c, 0);
	for (int i = 0; i < 3; i++) {
		close_call_poll(&c, 210u * (uint32_t)(i + 1), true, 409887500u, false, NULL);
	}
	uint32_t t0 = c.phase_ms;
	CHECK(close_call_poll(&c, t0 + CC_TONE_TIMEOUT_MS - 1u, false, 0, false, NULL) == CC_ACT_NONE);
	CHECK(close_call_poll(&c, t0 + CC_TONE_TIMEOUT_MS, false, 0, false, NULL) == CC_ACT_DONE);
	CHECK(c.phase == CC_DONE && c.tone.type == CC_TONE_NONE && c.found_hz == 409887500u);
}

static void test_end(void)
{
	close_call_t c;
	close_call_begin(&c, 0);
	close_call_end(&c);
	CHECK(c.phase == CC_OFF && !close_call_on(&c));
	CHECK(close_call_poll(&c, 1000, true, 145000000u, false, NULL) == CC_ACT_NONE);
}

int main(void)
{
	test_stable();
	test_unstable();
	test_tone_rules();
	test_dcs_settle_and_confirm();
	test_tone_filter();
	test_timeout();
	test_end();
	if (failures) {
		printf("closeCallTest: %d failures\n", failures);
		return 1;
	}
	printf("closeCallTest: all passed\n");
	return 0;
}
