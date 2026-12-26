/* fault_ladder_decode.h
   CUBIX K80: pure decoder for the eFuse fault ladder on one ADC pin.

   SPDX-License-Identifier: GPL-3.0-or-later

   This file has no Pico SDK dependencies, so it can be compiled and
   tested on a host (see contrib/cubix/fault_ladder_test.c).

   Circuit (ratiometric: the pull-up and ADC_VREF come from the same 3.3 V):

        3V3 ── R_PULLUP ──┬── ADC pin
                          ├── R_BASE ── GND            (always present)
                          ├── R_BRANCH ── FLT1..FLT4   (fan-branch eFuses, wired-OR)
                          ├── R_INPUT ─── FLT_IN       (12 V input eFuse)
                          └── R_SENSE ─── Cubix 12 V absent (0400Z_K80 rev B)

   An asserted open-drain FLT output pulls its resistor to ground. That
   gives four valid levels (none, branch, input, both). R_SENSE is optional
   (0 = not fitted) and doubles them to eight: it reports the Cubix's 12 V
   through an optocoupler and is not a fault. Anything outside every window (pull-up open, base resistor open, pin shorted to a
   rail, ladder not fitted) decodes as FAULT_LADDER_WIRING.
*/

#ifndef FANPICO_FAULT_LADDER_DECODE_H
#define FANPICO_FAULT_LADDER_DECODE_H 1

#include <stdint.h>

#define FAULT_LADDER_BRANCH   0x01  /* one or more fan-branch eFuses tripped */
#define FAULT_LADDER_INPUT    0x02  /* 12 V input eFuse tripped */
#define FAULT_LADDER_POWER_OFF 0x04 /* not a fault: no 12 V seen from the Cubix */
#define FAULT_LADDER_WIRING   0x40  /* reading outside every valid window */
#define FAULT_LADDER_PENDING  0x80  /* no debounced reading yet since boot */

#define FAULT_LADDER_CODES    8     /* 4 without R_SENSE */

/* state->cubix_power: the Cubix's 12 V as seen through the optocoupler */
enum { CUBIX_POWER_UNKNOWN = 0, CUBIX_POWER_ON, CUBIX_POWER_OFF_UNPROVEN, CUBIX_POWER_OFF };

struct fault_ladder_table {
	float nominal[FAULT_LADDER_CODES]; /* expected reading per code, fraction of VREF */
	unsigned int codes;                /* codes in use: 4, or 8 with R_SENSE */
	float window;                      /* accepted distance from a nominal reading */
};

/* Expected ADC reading (fraction of VREF) for a combination of asserted flags. */
static inline float fault_ladder_ratio(float r_pullup, float r_base,
				       float r_branch, float r_input,
				       float r_sense, unsigned int code)
{
	float g = 1.0f / r_base;

	if (code & FAULT_LADDER_BRANCH)
		g += 1.0f / r_branch;
	if (code & FAULT_LADDER_INPUT)
		g += 1.0f / r_input;
	if ((code & FAULT_LADDER_POWER_OFF) && r_sense > 0.0f)
		g += 1.0f / r_sense;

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
					   float r_sense, float window_fraction)
{
	float min_gap = 1.0f;

	t->codes = r_sense > 0.0f ? FAULT_LADDER_CODES : FAULT_LADDER_CODES / 2;
	for (unsigned int c = 0; c < FAULT_LADDER_CODES; c++)
		t->nominal[c] = fault_ladder_ratio(r_pullup, r_base, r_branch, r_input, r_sense, c);

	for (unsigned int i = 0; i < t->codes; i++) {
		for (unsigned int j = i + 1; j < t->codes; j++) {
			float gap = fault_ladder_absf(t->nominal[i] - t->nominal[j]);
			if (gap < min_gap)
				min_gap = gap;
		}
	}

	if (window_fraction > 0.49f)
		window_fraction = 0.49f;
	t->window = min_gap * window_fraction;
}

/* Map one averaged reading to a code (0..3, or 0..7 with R_SENSE) or FAULT_LADDER_WIRING. */
static inline uint8_t fault_ladder_decode(const struct fault_ladder_table *t, float ratio)
{
	for (unsigned int c = 0; c < t->codes; c++) {
		if (fault_ladder_absf(ratio - t->nominal[c]) <= t->window)
			return (uint8_t)c;
	}
	return FAULT_LADDER_WIRING;
}

#endif /* FANPICO_FAULT_LADDER_DECODE_H */
