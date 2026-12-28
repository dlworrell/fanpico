/* fault_ladder_test.c - host test for src/fault_ladder_decode.h (CUBIX K80, C13)

   SPDX-License-Identifier: GPL-3.0-or-later

   Build and run on any host with a C compiler:
     ./run_tests.sh   (or: cc -std=c99 -Wall -Wextra -I../../src -o fault_ladder_test fault_ladder_test.c)

   Values below must match src/boards/0804D_K80.h and 0400Z_K80.h.
*/

#include <stdio.h>
#include "fault_ladder_decode.h"

#define R_PULLUP  2000.0f
#define R_BASE    20000.0f
#define R_BRANCH  2490.0f
#define R_INPUT   4990.0f
#define R_SENSE   10000.0f         /* 0400Z_K80.h */
#define WINDOW    0.40f

#define TOL       0.01f            /* 1% resistors */
#define ADC_ERR   (25.0f / 4096.0f) /* +/-25 LSB, generous for RP2350 */

static int failures = 0;

static void expect(const char *what, uint8_t got, uint8_t want)
{
	if (got != want) {
		printf("FAIL  %-48s got 0x%02x want 0x%02x\n", what, got, want);
		failures++;
	}
}

static int run(float r_sense)
{
	struct fault_ladder_table t;
	char what[96];
	int corners = 0;

	fault_ladder_table_init(&t, R_PULLUP, R_BASE, R_BRANCH, R_INPUT, r_sense, WINDOW);

	if (t.codes == 8)
		printf("with the Cubix off: none %.4f  branch %.4f  input %.4f  both %.4f\n",
		       t.nominal[4], t.nominal[5], t.nominal[6], t.nominal[7]);
	printf("nominal ratios: none %.4f  branch %.4f  input %.4f  both %.4f  window +/-%.4f\n",
	       t.nominal[0], t.nominal[1], t.nominal[2], t.nominal[3], t.window);

	/* 1. each nominal reading decodes to its own code */
	for (unsigned c = 0; c < t.codes; c++) {
		snprintf(what, sizeof(what), "nominal code %u", c);
		expect(what, fault_ladder_decode(&t, t.nominal[c]), (uint8_t)c);
	}

	/* 2. every +/-1% corner of the five resistors, plus ADC error either way */
	for (unsigned c = 0; c < t.codes; c++) {
		for (unsigned m = 0; m < 32; m++) {
			float k[5];
			for (int i = 0; i < 5; i++)
				k[i] = (m & (1u << i)) ? 1.0f + TOL : 1.0f - TOL;
			float r = fault_ladder_ratio(R_PULLUP * k[0], R_BASE * k[1],
						     R_BRANCH * k[2], R_INPUT * k[3], r_sense * k[4], c);
			for (int e = -1; e <= 1; e++) {
				snprintf(what, sizeof(what), "code %u corner %u adc %+d", c, m, e);
				expect(what, fault_ladder_decode(&t, r + e * ADC_ERR), (uint8_t)c);
				corners++;
			}
		}
	}

	/* 3. wiring faults must not look healthy */
	expect("pin at 0 V (pull-up open / short to GND)", fault_ladder_decode(&t, 0.0f), FAULT_LADDER_WIRING);
	expect("pin at 3.3 V (base open, short to 3V3)", fault_ladder_decode(&t, 1.0f), FAULT_LADDER_WIRING);
	expect("full-scale reading", fault_ladder_decode(&t, 4095.0f / 4096.0f), FAULT_LADDER_WIRING);
	expect("below the lowest level", fault_ladder_decode(&t, t.nominal[t.codes - 1] - 2 * t.window), FAULT_LADDER_WIRING);
	if (r_sense > 0.0f) {
		/* a missing R_BASE must not pass as any code */
		expect("base resistor open, Cubix off", fault_ladder_decode(&t, 1.0f / (1.0f + R_PULLUP / r_sense)), FAULT_LADDER_WIRING);
	} else {
		expect("between none and input", fault_ladder_decode(&t, (t.nominal[0] + t.nominal[2]) / 2), FAULT_LADDER_WIRING);
		expect("between input and branch", fault_ladder_decode(&t, (t.nominal[2] + t.nominal[1]) / 2), FAULT_LADDER_WIRING);
		expect("between branch and both", fault_ladder_decode(&t, (t.nominal[1] + t.nominal[3]) / 2), FAULT_LADDER_WIRING);
	}

	/* 4. the windows can never overlap */
	for (unsigned i = 0; i < t.codes; i++)
		for (unsigned j = i + 1; j < t.codes; j++) {
			float gap = fault_ladder_absf(t.nominal[i] - t.nominal[j]);
			if (gap <= 2 * t.window) {
				printf("FAIL  windows %u and %u overlap\n", i, j);
				failures++;
			}
		}

	/* 5. window fraction is clamped below 0.5 */
	{
		struct fault_ladder_table w;
		fault_ladder_table_init(&w, R_PULLUP, R_BASE, R_BRANCH, R_INPUT, r_sense, 0.9f);
		float min_gap = t.window / WINDOW;
		if (w.window > 0.4901f * min_gap) {
			printf("FAIL  window fraction not clamped\n");
			failures++;
		}
	}

	return corners;
}

int main(void)
{
	int corners = run(0.0f);        /* 0804D_K80 */

	corners += run(R_SENSE);        /* 0400Z_K80 rev B */
	printf("%d corner checks, %s (%d failure%s)\n", corners,
	       failures ? "FAILED" : "all passed", failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
