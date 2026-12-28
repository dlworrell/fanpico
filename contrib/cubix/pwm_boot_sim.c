/* pwm_boot_sim.c - C06: fan PWM outputs from power-on to the first update
   SPDX-License-Identifier: GPL-3.0-or-later

   Runs the real src/pwm.c (built for a board profile) on a model of the
   RP2350's GPIO and PWM hardware and records every fan output's duty
   cycle after every hardware call, from reset until the firmware hands
   the outputs to the configuration.

   The model takes the worst case where the datasheet leaves room:
   - a slice's compare value (CC) is double-buffered: a new value only
     takes effect at the next counter wrap, also while the slice is
     disabled (so a disabled slice keeps its old value);
   - a pin under PWM control outputs (counter < CC); a disabled slice
     after pwm_init() has counter 0, so it outputs high only if CC > 0;
   - a pin not driven by the chip (after reset, or an input) reads as
     100%: the board's pull-up on the fan PWM line (PROT-04), and these
     Delta fans run at full speed on an open PWM wire.

   Usage: pwm_boot_sim k80|stock */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"
#include "fanpico.h"

extern uint8_t fan_gpio_pwm_map[FAN_MAX_COUNT];   /* src/pwm.c */

#define NPINS   30
#define NSLICES 12
#define CLK_HZ  150000000ull

static uint64_t now_ns;   /* model time */

static struct { enum gpio_function fn; bool oe, out; } pin[NPINS];
static struct {
	bool enabled, phase_correct;
	uint16_t top, ctr;
	uint16_t cc[2], cc_next[2];
	uint64_t next_wrap_ns;
} sl[NSLICES];

static int watching;               /* recording the boot window */
static float min_duty[FAN_MAX_COUNT];
static char first_dip[200];

static uint64_t period_ns(int s)
{
	return (uint64_t)(sl[s].top + 1) * (sl[s].phase_correct ? 2 : 1) * 1000000000ull / CLK_HZ;
}

static float pin_duty(uint p)
{
	if (pin[p].fn == GPIO_FUNC_PWM) {
		int s = (p >> 1) % NSLICES, ch = p & 1;
		uint32_t cc = sl[s].cc[ch], full = (uint32_t)sl[s].top + 1;
		if (!sl[s].enabled)
			return cc > sl[s].ctr ? 100.0f : 0.0f;
		return cc >= full ? 100.0f : 100.0f * cc / full;
	}
	if (pin[p].fn == GPIO_FUNC_SIO && pin[p].oe)
		return pin[p].out ? 100.0f : 0.0f;
	return 100.0f;   /* not driven: board pull-up, full speed */
}

static void observe(const char *what)
{
	if (!watching)
		return;
	for (int i = 0; i < FAN_COUNT; i++) {
		float d = pin_duty(fan_gpio_pwm_map[i]);
		if (d < min_duty[i]) {
			if (!first_dip[0])
				snprintf(first_dip, sizeof(first_dip), "fan%d at %.1f%% after %s (t=%.1f us)",
					 i + 1, d, what, now_ns / 1000.0);
			min_duty[i] = d;
		}
	}
}

/* time passes: running slices wrap and load their buffered CC */
static void advance(uint64_t ns, const char *what)
{
	uint64_t end = now_ns + ns;
	for (;;) {
		uint64_t next = end;
		for (int s = 0; s < NSLICES; s++)
			if (sl[s].enabled && sl[s].next_wrap_ns < next)
				next = sl[s].next_wrap_ns;
		now_ns = next;
		for (int s = 0; s < NSLICES; s++)
			if (sl[s].enabled && sl[s].next_wrap_ns <= now_ns) {
				sl[s].cc[0] = sl[s].cc_next[0];
				sl[s].cc[1] = sl[s].cc_next[1];
				sl[s].next_wrap_ns += period_ns(s);
			}
		observe(what);
		if (now_ns >= end)
			break;
	}
}

static void hw_call(const char *what)
{
	observe(what);
	advance(100, what);   /* each register access takes a little time */
}

/* ---- Pico SDK, modelled ---- */
absolute_time_t get_absolute_time(void) { return now_ns / 1000; }
void busy_wait_us(uint64_t us) { advance(us * 1000, "busy_wait_us"); }
void busy_wait_ms(uint32_t ms) { advance((uint64_t)ms * 1000000, "busy_wait_ms"); }

void gpio_init(uint g) { pin[g].fn = GPIO_FUNC_SIO; pin[g].oe = false; pin[g].out = false; hw_call("gpio_init"); }
void gpio_set_dir(uint g, bool out) { pin[g].oe = out; hw_call("gpio_set_dir"); }
void gpio_put(uint g, bool v) { pin[g].out = v; hw_call("gpio_put"); }
void gpio_set_function(uint g, enum gpio_function fn) { pin[g].fn = fn; hw_call("gpio_set_function"); }

pwm_config pwm_get_default_config(void)
{
	pwm_config c = { false, 1.0f, 0xffff, PWM_DIV_FREE_RUNNING };
	return c;
}
void pwm_config_set_clkdiv(pwm_config *c, float d) { c->clkdiv = d; }
void pwm_config_set_clkdiv_mode(pwm_config *c, enum pwm_clkdiv_mode m) { c->div_mode = m; }
void pwm_config_set_phase_correct(pwm_config *c, bool p) { c->phase_correct = p; }
void pwm_config_set_wrap(pwm_config *c, uint16_t w) { c->top = w; }
uint pwm_gpio_to_slice_num(uint g) { return (g >> 1) % NSLICES; }
uint pwm_gpio_to_channel(uint g) { return g & 1; }

void pwm_set_enabled(uint s, bool e)
{
	if (e && !sl[s].enabled)
		sl[s].next_wrap_ns = now_ns + period_ns(s);
	sl[s].enabled = e;
	hw_call("pwm_set_enabled");
}

/* as the SDK: disable, counter 0, CC 0, top and divider, then start */
void pwm_init(uint s, pwm_config *c, bool start)
{
	sl[s].enabled = false;
	sl[s].ctr = 0;
	sl[s].cc_next[0] = sl[s].cc_next[1] = 0;   /* buffered (worst case) */
	sl[s].top = c->top;
	sl[s].phase_correct = c->phase_correct;
	hw_call("pwm_init");
	if (start)
		pwm_set_enabled(s, true);
}

void pwm_set_gpio_level(uint g, uint16_t level)
{
	sl[(g >> 1) % NSLICES].cc_next[g & 1] = level;
	hw_call("pwm_set_gpio_level");
}
void pwm_set_counter(uint s, uint16_t c) { sl[s].ctr = c; hw_call("pwm_set_counter"); }
uint16_t pwm_get_counter(uint s) { return sl[s].ctr; }

/* ---- the rest of src/pwm.c's dependencies ---- */
void log_msg(int priority, const char *format, ...) { (void)priority; (void)format; }
double sensor_get_duty(const struct temp_map *map, double temp) { (void)map; return temp; }
float filter(enum signal_filter_types filter, void *ctx, float input) { (void)filter; (void)ctx; return input; }

/* ---- the test ---- */
static int failures;
static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failures++;
}

static void reset_chip(void)
{
	memset(pin, 0, sizeof(pin));
	for (int p = 0; p < NPINS; p++)
		pin[p].fn = GPIO_FUNC_NULL;
	memset(sl, 0, sizeof(sl));
	now_ns = 0;
	first_dip[0] = 0;
	for (int i = 0; i < FAN_MAX_COUNT; i++)
		min_duty[i] = 100.0f;
}

static float min_all(void)
{
	float m = 100.0f;
	for (int i = 0; i < FAN_COUNT; i++)
		if (min_duty[i] < m)
			m = min_duty[i];
	return m;
}

int main(int argc, char **argv)
{
	int k80 = argc > 1 && !strcmp(argv[1], "k80");

	printf("pwm_boot_sim: board %s, %d fans\n", FANPICO_MODEL, FAN_COUNT);
	reset_chip();
	watching = 1;
	observe("reset");
	check("after reset, before any firmware: every fan PWM line at 100% (board pull-up)", min_all() >= 100.0f);

	presetup_pwm_outputs();
#if CUBIX_K80_PROFILE
	check("presetup_pwm_outputs(): every fan PWM line driven high (100%), no low pulse", min_all() >= 100.0f);
#else
	check("stock profile (unchanged): presetup_pwm_outputs() drives a short low pulse first",
	      min_all() == 0.0f);
	first_dip[0] = 0;
	for (int i = 0; i < FAN_MAX_COUNT; i++)
		min_duty[i] = 100.0f;
#endif

#if CUBIX_K80_PROFILE
	if (!k80) { printf("FAIL  built for a K80 profile, run as stock\n"); return 1; }
	check("FAN_BOOT_DUTY is 100%", FAN_BOOT_DUTY == 100.0f);
	advance(500000000, "setup() before the PWM set-up");   /* config load, display, network */
	boot_pwm_outputs();
	advance(2000000000, "time to core1's first update_outputs()");
	if (first_dip[0])
		printf("      first dip: %s\n", first_dip);
	check("boot_pwm_outputs() and the wait for the first update: no fan output ever below 100%",
	      min_all() >= 100.0f);
	{
		int all_pwm = 1, all_25k = 1;
		for (int i = 0; i < FAN_COUNT; i++) {
			uint p = fan_gpio_pwm_map[i];
			int s = (p >> 1) % NSLICES;
			all_pwm &= pin[p].fn == GPIO_FUNC_PWM && sl[s].enabled;
			all_25k &= period_ns(s) == 40000;
		}
		check("afterwards every fan pin is on its running PWM slice", all_pwm);
		check("  ...at 25 kHz (phase-correct, top 2999 at 150 MHz)", all_25k);
	}
	watching = 0;
	for (int i = 0; i < FAN_COUNT; i++)
		set_pwm_duty_cycle(i, 40.0f);
	advance(100000, "settle");
	{
		int ok = 1;
		for (int i = 0; i < FAN_COUNT; i++) {
			float d = pin_duty(fan_gpio_pwm_map[i]);
			ok &= d > 39.9f && d < 40.1f;
		}
		check("the configuration still controls the fans afterwards (40% written, 40% out)", ok);
	}
	{
		/* the K80 default: fans fixed at 100%. With fan_duty_prev at
		   FAN_BOOT_DUTY, update_outputs() sees no change and writes nothing */
		static struct fanpico_config cfg;
		static struct fanpico_state st;
		for (int i = 0; i < FAN_COUNT; i++) {
			struct fan_output *f = &cfg.fans[i];
			f->s_type = PWM_FIXED; f->s_id = 100; f->filter = FILTER_NONE;
			f->map.points = 2;
			f->map.pwm[0][0] = 0; f->map.pwm[0][1] = 0;
			f->map.pwm[1][0] = 100; f->map.pwm[1][1] = 100;
			f->pwm_coefficient = 1.0; f->min_pwm = 0; f->max_pwm = 100;
		}
		int ok = 1;
		for (int i = 0; i < FAN_COUNT; i++)
			ok &= calculate_pwm_duty(&st, &cfg, i) == FAN_BOOT_DUTY;
		check("the K80 default configuration (fixed 100%) asks for exactly FAN_BOOT_DUTY", ok);
	}
#else
	if (k80) { printf("FAIL  built for a stock profile, run as k80\n"); return 1; }
	advance(500000000, "setup() before the PWM set-up");
	setup_pwm_outputs();
	setup_pwm_inputs();
	if (first_dip[0])
		printf("      first dip: %s\n", first_dip);
	check("stock profile (unchanged): setup_pwm_outputs() drops the fan outputs to 0% (the reason for C06)",
	      min_all() == 0.0f);
#endif
	printf("%s (%d failure%s)\n", failures ? "FAILED" : "pwm boot: all passed", failures,
	       failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
