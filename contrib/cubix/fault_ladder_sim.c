/* fault_ladder_sim.c - host test of src/fault_ladder.c debounce and latching (CUBIX K80, C13)

   SPDX-License-Identifier: GPL-3.0-or-later

   Compiles the real src/fault_ladder.c against small stubs (run_tests.sh):
     ./run_tests.sh
*/

#include <stdarg.h>
#include <string.h>
#include "fanpico.h"
#include "hardware/adc.h"

static float pin_ratio = 0.0f;     /* what the ADC pin sees, fraction of VREF */
static int verbose = 0;
static int failures = 0;

void adc_gpio_init(unsigned int gpio) { (void)gpio; }
void adc_select_input(unsigned int input) { (void)input; }
uint16_t adc_read(void)
{
	float v = pin_ratio * ADC_MAX_VALUE;
	if (v > ADC_MAX_VALUE - 1) v = ADC_MAX_VALUE - 1;
	if (v < 0) v = 0;
	return (uint16_t)(v + 0.5f);
}
void log_msg(int priority, const char *format, ...)
{
	va_list ap;
	if (!verbose) return;
	va_start(ap, format);
	printf("  log(%d): ", priority);
	vprintf(format, ap);
	printf("\n");
	va_end(ap);
}

#ifndef FAULT_LADDER_R_SENSE
#define FAULT_LADDER_R_SENSE 0.0f
#endif

static float level(unsigned code)
{
	return fault_ladder_ratio(FAULT_LADDER_R_PULLUP, FAULT_LADDER_R_BASE,
				  FAULT_LADDER_R_BRANCH, FAULT_LADDER_R_INPUT, FAULT_LADDER_R_SENSE, code);
}

static void tick(struct fanpico_state *s, int n)
{
	while (n-- > 0)
		fault_ladder_update(s);
}

static void check(const char *step, struct fanpico_state *s, uint8_t now, uint8_t latched)
{
	char a[48], b[48], c[48], d[48];
	int ok = (s->fault_now == now && s->fault_latched == latched);
	printf("%s  %-52s now=%-14s latched=%s\n", ok ? "ok  " : "FAIL", step,
	       fault_ladder_str(s->fault_now, a, sizeof(a)),
	       fault_ladder_str(s->fault_latched, b, sizeof(b)));
	if (!ok) {
		printf("      expected now=%s latched=%s\n",
		       fault_ladder_str(now, c, sizeof(c)), fault_ladder_str(latched, d, sizeof(d)));
		failures++;
	}
}

/* The Cubix 12 V sense (0400Z_K80 rev B): never a fault, and a fault never
 * hides it. */
static void check_power(const char *step, struct fanpico_state *s, uint8_t want, uint8_t now)
{
	int ok = (s->cubix_power == want && s->fault_now == now);
	printf("%s  %-52s cubix=%s\n", ok ? "ok  " : "FAIL", step, cubix_power_str(s->cubix_power));
	if (!ok)
		failures++;
}

static void sense_checks(void)
{
	struct fanpico_state s = { FAULT_LADDER_PENDING, 0, 0.0f, CUBIX_POWER_UNKNOWN };
	const uint8_t off = FAULT_LADDER_POWER_OFF;

	pin_ratio = level(off);
	tick(&s, 3);
	check_power("no 12 V since boot: off, but unproven", &s, CUBIX_POWER_OFF_UNPROVEN, 0);
	pin_ratio = level(0);
	tick(&s, 2);
	check_power("12 V returns, 2 readings: not yet", &s, CUBIX_POWER_OFF_UNPROVEN, 0);
	tick(&s, 1);
	check_power("12 V returns, 3 readings: on", &s, CUBIX_POWER_ON, 0);
	pin_ratio = level(off);
	tick(&s, 3);
	check_power("12 V gone after being seen: off", &s, CUBIX_POWER_OFF, 0);
	check("power off is not a fault and is not latched", &s, 0, 0);
	for (uint8_t f = 1; f <= 3; f++) {
		pin_ratio = level(f | off);
		tick(&s, 3);
		check_power("off, with an eFuse tripped", &s, CUBIX_POWER_OFF, f);
		pin_ratio = level(f);
		tick(&s, 3);
		check_power("on, with an eFuse tripped", &s, CUBIX_POWER_ON, f);
	}
	pin_ratio = 0.0f;
	tick(&s, 3);
	check_power("ladder wiring fault: unknown, never off", &s, CUBIX_POWER_UNKNOWN, FAULT_LADDER_WIRING);
}

int main(int argc, char **argv)
{
	struct fanpico_state s = { FAULT_LADDER_PENDING, 0, 0.0f, CUBIX_POWER_UNKNOWN };

	(void)argv;
	verbose = (argc > 1);
	fault_ladder_init();
	if (FAULT_LADDER_R_SENSE > 0.0f)
		sense_checks();

	check("boot, before any reading", &s, FAULT_LADDER_PENDING, 0);

	pin_ratio = level(0);
	tick(&s, 2);
	check("2 healthy readings: still pending", &s, FAULT_LADDER_PENDING, 0);
	tick(&s, 1);
	check("3rd healthy reading: debounced healthy", &s, 0, 0);

	pin_ratio = level(FAULT_LADDER_BRANCH);
	tick(&s, 2);
	check("branch trip, 2 readings: not yet", &s, 0, 0);
	tick(&s, 1);
	check("branch trip, 3 readings: BRANCH, latched", &s, FAULT_LADDER_BRANCH, FAULT_LADDER_BRANCH);

	fault_ladder_request_clear();
	tick(&s, 1);
	check("clear while still tripped: stays latched", &s, FAULT_LADDER_BRANCH, FAULT_LADDER_BRANCH);

	pin_ratio = level(0);
	tick(&s, 3);
	check("branch reset by hand: now healthy, still latched", &s, 0, FAULT_LADDER_BRANCH);

	fault_ladder_request_clear();
	tick(&s, 1);
	check("clear after fault gone: latch cleared", &s, 0, 0);

	/* a one-reading glitch must not change anything */
	pin_ratio = level(FAULT_LADDER_INPUT);
	tick(&s, 1);
	pin_ratio = level(0);
	tick(&s, 3);
	check("single-reading glitch: ignored", &s, 0, 0);

	/* alternating readings never settle, so state holds */
	for (int i = 0; i < 10; i++) {
		pin_ratio = level(i & 1 ? FAULT_LADDER_INPUT : 0);
		tick(&s, 1);
	}
	check("alternating readings: no change", &s, 0, 0);

	pin_ratio = level(FAULT_LADDER_BRANCH | FAULT_LADDER_INPUT);
	tick(&s, 3);
	check("both tripped", &s, FAULT_LADDER_BRANCH | FAULT_LADDER_INPUT,
	      FAULT_LADDER_BRANCH | FAULT_LADDER_INPUT);

	pin_ratio = level(FAULT_LADDER_INPUT);
	tick(&s, 3);
	fault_ladder_request_clear();
	tick(&s, 1);
	check("branch reset, input still tripped, clear", &s, FAULT_LADDER_INPUT, FAULT_LADDER_INPUT);

	pin_ratio = 1.0f;                     /* base resistor open / short to 3V3 */
	tick(&s, 3);
	check("pin at 3.3 V: WIRING", &s, FAULT_LADDER_WIRING, FAULT_LADDER_INPUT | FAULT_LADDER_WIRING);

	pin_ratio = 0.0f;                     /* pull-up open / short to GND */
	tick(&s, 3);
	check("pin at 0 V: WIRING", &s, FAULT_LADDER_WIRING, FAULT_LADDER_INPUT | FAULT_LADDER_WIRING);

	pin_ratio = level(0);
	tick(&s, 3);
	fault_ladder_request_clear();
	tick(&s, 1);
	check("repaired, all reset, clear: healthy", &s, 0, 0);

	if (FAULT_LADDER_R_SENSE <= 0.0f)
		check_power("board without the sense input: unknown", &s, CUBIX_POWER_UNKNOWN, 0);

	printf("%s (%d failure%s)\n", failures ? "FAILED" : "all passed",
	       failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
