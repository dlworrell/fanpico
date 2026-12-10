/* fault_ladder_decode.h
   CUBIX K80: pure decoder for the eFuse fault ladder on one ADC pin.

   SPDX-License-Identifier: GPL-3.0-or-later

   This file has no Pico SDK dependencies, so it can be compiled and
   tested on a host (see contrib/cubix/fault_ladder_test.c).

   Circuit (ratiometric: the pull-up and ADC_VREF come from the same 3.3 V):

        3V3 ── R_PULLUP ──┬── ADC pin
                          ├── R_BASE ── GND            (always present)
                          ├── R_BRANCH ── FLT1..FLT4   (fan-branch eFuses, wired-OR)
                          └── R_INPUT ─── FLT_IN       (12 V input eFuse)

   An asserted open-drain FLT output pulls its resistor to ground. That
   gives four valid levels (none, branch, input, both). Anything outside
   all four windows (pull-up open, base resistor open, pin shorted to a
   rail, ladder not fitted) decodes as FAULT_LADDER_WIRING.
*/

#ifndef FANPICO_FAULT_LADDER_DECODE_H
#define FANPICO_FAULT_LADDER_DECODE_H 1

#include <stdint.h>

#define FAULT_LADDER_BRANCH   0x01  /* one or more fan-branch eFuses tripped */
#define FAULT_LADDER_INPUT    0x02  /* 12 V input eFuse tripped */
#define FAULT_LADDER_WIRING   0x40  /* reading outside every valid window */
#define FAULT_LADDER_PENDING  0x80  /* no debounced reading yet since boot */

#define FAULT_LADDER_CODES    4

struct fault_ladder_table {
	float nominal[FAULT_LADDER_CODES]; /* expected reading per code, fraction of VREF */
	float window;                      /* accepted distance from a nominal reading */
};

/* Expected ADC reading (fraction of VREF) for a combination of asserted flags. */
static inline float fault_ladder_ratio(float r_pullup, float r_base,
				       float r_branch, float r_input,
				       unsigned int code)
{
	float g = 1.0f / r_base;

	if (code & FAULT_LADDER_BRANCH)
		g += 1.0f / r_branch;
	if (code & FAULT_LADDER_INPUT)
		g += 1.0f / r_input;

	return 1.0f / (1.0f + r_pullup * g);
}

static inline float fault_ladder_absf(float x)
{
	return (x < 0.0f ? -x : x);
}

/* Fill the table. window_fraction is the share of the smallest gap between
 * two nominal readings that each code may claim; keep it below 0.5 so the
 * windows can never overlap. */
static inline void fault_ladder_table_init(struct fault_ladder_table *t,
					   float r_pullup, float r_base,
					   float r_branch, float r_input,
					   float window_fraction)
{
	float min_gap = 1.0f;

	for (unsigned int c = 0; c < FAULT_LADDER_CODES; c++)
		t->nominal[c] = fault_ladder_ratio(r_pullup, r_base, r_branch, r_input, c);

	for (unsigned int i = 0; i < FAULT_LADDER_CODES; i++) {
		for (unsigned int j = i + 1; j < FAULT_LADDER_CODES; j++) {
			float gap = fault_ladder_absf(t->nominal[i] - t->nominal[j]);
			if (gap < min_gap)
				min_gap = gap;
		}
	}

	if (window_fraction > 0.49f)
		window_fraction = 0.49f;
	t->window = min_gap * window_fraction;
}

/* Map one averaged reading to a code (0..3) or FAULT_LADDER_WIRING. */
static inline uint8_t fault_ladder_decode(const struct fault_ladder_table *t, float ratio)
{
	for (unsigned int c = 0; c < FAULT_LADDER_CODES; c++) {
		if (fault_ladder_absf(ratio - t->nominal[c]) <= t->window)
			return (uint8_t)c;
	}
	return FAULT_LADDER_WIRING;
}

#endif /* FANPICO_FAULT_LADDER_DECODE_H */
