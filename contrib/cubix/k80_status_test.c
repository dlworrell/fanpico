/* k80_status_test.c - C07: the real src/k80_status.c, on the host
   SPDX-License-Identifier: GPL-3.0-or-later

   k80_status_test unit
       Scenarios on simulated time, 500 ms steps, checking every line.
   k80_status_test feed healthy|stall|silent
       Prints the controller's lines in real time (every 500 ms, CRLF as
       the Pico's USB console sends them) for k80_status_test.sh, which
       pipes them into llm.asm's real scripts/k80/guard.sh:
       healthy  boot, then OK until stopped
       stall    boot, OK, then fan2 stops: WARN, then FAULT
       silent   boot, OK for 4 s, then nothing (a hung controller) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "k80_status.h"

static int failures;
static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failures++;
}

/* a healthy 0400Z_K80 at time t: 4 fans at 100%, 23,000 rpm, 4 buses OK,
   8 probes fresh */
static void healthy(struct k80_inputs *in, uint32_t t)
{
	memset(in, 0, sizeof(*in));
	in->now_ms = t;
	in->core1_age_ms = 300;
	in->efuse_supported = true;
	in->efuse_str = "NONE";
	in->n_fans = 4;
	in->populated = 0x0f;
	for (int i = 0; i < 4; i++) {
		in->duty[i] = 100;
		in->rpm[i] = 23000 + 10 * i;
	}
	in->n_buses = 4;
	for (int b = 0; b < 4; b++) {
		in->bus_ok[b] = true;
		in->bus_str[b] = "OK";
	}
	in->n_probes = 8;
	for (int p = 0; p < 8; p++) {
		in->probe_vsensor[p] = p + 1;
		in->probe_state[p] = K80_PROBE_FRESH;
	}
}

/* boot: fans ramp to speed over 2 s; probes first read at 5.5 s */
static void booting(struct k80_inputs *in, uint32_t t)
{
	healthy(in, t);
	for (int i = 0; i < 4; i++)
		in->rpm[i] = t >= 2000 ? 23000 : 11.5f * t;
	if (t < 5500)
		for (int p = 0; p < 8; p++)
			in->probe_state[p] = K80_PROBE_STALE;
}

static int starts(const char *line, const char *p) { return !strncmp(line, p, strlen(p)); }

static const char *step(struct k80_status *s, struct k80_inputs *in, char *buf)
{
	return k80_status_step(s, in, buf, K80_LINE_MAX);
}

/* run from t0 to t1 (ms) with a given input function; count line kinds */
struct counts { int ok, wait, warn, fault, other; uint32_t first_ok, last_ok, first_fault; char last[K80_LINE_MAX]; };
static void run(struct k80_status *s, uint32_t t0, uint32_t t1,
		void (*fill)(struct k80_inputs *, uint32_t), struct counts *c)
{
	char buf[K80_LINE_MAX];
	struct k80_inputs in;

	memset(c, 0, sizeof(*c));
	c->first_ok = c->first_fault = UINT32_MAX;
	c->last_ok = 0;
	for (uint32_t t = t0; t <= t1; t += K80_STATUS_PERIOD_MS) {
		fill(&in, t);
		const char *l = step(s, &in, buf);
		if (starts(l, "OK ")) { c->ok++; c->last_ok = t; if (c->first_ok == UINT32_MAX) c->first_ok = t; }
		else if (starts(l, "WAIT ")) c->wait++;
		else if (starts(l, "WARN ")) c->warn++;
		else if (starts(l, "FAULT ")) { c->fault++; if (c->first_fault == UINT32_MAX) c->first_fault = t; }
		else c->other++;
		if (strchr(l, '\n') || strchr(l, '\r') || strlen(l) >= K80_LINE_MAX) c->other++;
		snprintf(c->last, sizeof(c->last), "%s", l);
	}
}

static uint32_t stall_at;
static void stall(struct k80_inputs *in, uint32_t t) { healthy(in, t); if (t >= stall_at) in->rpm[1] = 0; }
static void glitch(struct k80_inputs *in, uint32_t t) { healthy(in, t); if (t >= 40000 && t < 41000) in->rpm[2] = 3000; }
static void efuse_boot(struct k80_inputs *in, uint32_t t) { booting(in, t); if (t >= 1000) { in->efuse_latched = 2; in->efuse_str = "BRANCH"; } }
static void bus_empty(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->bus_ok[1] = false; in->bus_str[1] = "EMPTY"; }
static void probe_missing(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->probe_state[5] = K80_PROBE_MISSING; }
static void probe_stale(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->probe_state[2] = K80_PROBE_STALE; }
static void no_probes(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->n_probes = 0; }
static void low_duty(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->duty[0] = 50; }
static void rated_fastest(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->rpm[3] = 24840; }
static void rated_slowest(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->rpm[3] = 21160; }
static void half_speed(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->rpm[3] = 12000; }
static void too_fast(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->rpm[3] = 40000; }
static void core1_hung(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->core1_age_ms = t > 30000 ? t - 30000 + 300 : 300; }
static void spare_outputs(struct k80_inputs *in, uint32_t t) { healthy(in, t); in->n_fans = 8; }   /* fans 5-8 at 0 rpm, 0% */
static void everything(struct k80_inputs *in, uint32_t t)
{
	healthy(in, t);
	in->n_fans = 8; in->populated = 0xff;
	for (int i = 0; i < 8; i++) { in->rpm[i] = 0; in->duty[i] = 0; }
	for (int b = 0; b < 4; b++) { in->bus_ok[b] = false; in->bus_str[b] = "PARASITE"; }
	for (int p = 0; p < 8; p++) in->probe_state[p] = K80_PROBE_MISSING;
	in->core1_age_ms = 99999;
}

static int unit(void)
{
	struct k80_status s;
	struct counts c;
	char buf[K80_LINE_MAX];
	struct k80_inputs in;

	k80_status_init(&s);
	healthy(&in, 20000);
	step(&s, &in, buf);
	check("healthy: the line is OK, with each fan's rpm", !strcmp(buf, "OK fans 23000,23010,23020,23030 rpm; 8 probes fresh; buses OK"));

	k80_status_init(&s);
	run(&s, 0, 30000, booting, &c);
	check("boot: WAIT while fans spin up and probes are unread, never FAULT", c.wait > 0 && c.fault == 0 && c.warn == 0 && c.other == 0);
	check("  ...first OK as soon as everything is up (5.5 s), within kit.sh's 2 x heartbeat (10 s)", c.first_ok == 5500);
	check("  ...then OK on every 500 ms line (heartbeat margin for fan_heartbeat_s=1)", c.ok == (30000 - 5500) / 500 + 1);

	k80_status_init(&s);
	run(&s, 0, 30000, booting, &c);
	stall_at = 40000;
	run(&s, 30500, 60000, stall, &c);
	check("fan2 stops: WARN first, FAULT after 3 s", c.warn == 6 && c.first_fault == 43000);
	check("  ...the FAULT line names it", !strcmp(c.last, "FAULT fan2 0 rpm"));
	check("  ...no OK once fan2 has stopped", c.last_ok < stall_at);
	run(&s, 60500, 70000, healthy, &c);
	check("  ...FAULT stays latched after the fan recovers (the guard latches it too)", c.ok == 0 && c.warn == 0 && c.wait == 0 && c.fault == 20);
	k80_status_clear(&s);
	run(&s, 70500, 75000, healthy, &c);
	check("SYS:FAULTS:CLEAR with the fault gone: OK again at once", c.ok == 10 && c.fault == 0);
	stall_at = 0;
	run(&s, 75500, 80000, stall, &c);
	k80_status_clear(&s);
	run(&s, 80500, 90000, stall, &c);
	check("SYS:FAULTS:CLEAR with the fault still there: WARN, then FAULT again after 3 s (no new grace period)",
	      c.ok == 0 && c.warn == 6 && c.first_fault == 83500);

	k80_status_init(&s);
	run(&s, 0, 60000, glitch, &c);
	check("a 1 s tach glitch: WARN, then OK again, no FAULT", c.warn == 2 && c.fault == 0);

	k80_status_init(&s);
	run(&s, 0, 10000, efuse_boot, &c);
	check("a latched eFuse fault: FAULT at once, even during the grace period", c.first_fault == 1000);
	check("  ...naming it first", starts(c.last, "FAULT eFuse BRANCH; "));

	k80_status_init(&s);
	run(&s, 0, 20000, bus_empty, &c);
	check("1-Wire bus 2 EMPTY: WAIT in the grace period, FAULT once it ends (failing since boot)",
	      c.first_fault == K80_STATUS_GRACE_MS && c.ok == 0 && !strcmp(c.last, "FAULT 1-Wire bus 2 EMPTY"));

	k80_status_init(&s);
	run(&s, 0, 20000, probe_missing, &c);
	check("a bound probe missing: FAULT, naming its vsensor", c.ok == 0 && !strcmp(c.last, "FAULT vsensor6 probe missing"));
	k80_status_init(&s);
	run(&s, 0, 20000, probe_stale, &c);
	check("a bound probe stale: FAULT", c.ok == 0 && !strcmp(c.last, "FAULT vsensor3 probe stale"));
	k80_status_init(&s);
	run(&s, 0, 20000, no_probes, &c);
	check("no probe bound: never OK, FAULT", c.ok == 0 && !strcmp(c.last, "FAULT 0 probes bound, 1 needed"));

	k80_status_init(&s);
	run(&s, 0, 20000, low_duty, &c);
	check("fan1 commanded at 50%: FAULT", c.ok == 0 && !strcmp(c.last, "FAULT fan1 at 50%"));
	k80_status_init(&s);
	run(&s, 0, 20000, rated_fastest, &c);
	check("fan4 at 24,840 rpm, the fastest Delta rates it: OK", c.ok > 0 && !strncmp(c.last, "OK ", 3));
	k80_status_init(&s);
	run(&s, 0, 20000, rated_slowest, &c);
	check("fan4 at 21,160 rpm, the slowest Delta rates it: OK", c.ok > 0 && !strncmp(c.last, "OK ", 3));
	k80_status_init(&s);
	run(&s, 0, 20000, half_speed, &c);
	check("fan4 at 12,000 rpm while commanded 100%: FAULT", c.ok == 0 && !strcmp(c.last, "FAULT fan4 12000 rpm"));
	k80_status_init(&s);
	run(&s, 0, 20000, too_fast, &c);
	check("fan4 tach at 40,000 rpm (not believable): FAULT", c.ok == 0 && !strcmp(c.last, "FAULT fan4 40000 rpm"));

	k80_status_init(&s);
	run(&s, 0, 40000, core1_hung, &c);
	check("core1 stops publishing: OK stops within 2.5 s, FAULT 3 s later",
	      c.first_fault <= 30000 + K80_STATUS_CORE1_MS + 500 + K80_STATUS_FAULT_MS && starts(c.last, "FAULT core1 state"));

	k80_status_init(&s);
	run(&s, 0, 20000, spare_outputs, &c);
	check("fan outputs 5-8 not populated (0 rpm, 0%): ignored, OK", c.fault == 0 && c.first_ok == 0);

	k80_status_init(&s);
	run(&s, 0, 20000, everything, &c);
	check("everything failing at once: one FAULT line, cut to length safely", c.other == 0 && starts(c.last, "FAULT core1 state") && strlen(c.last) < K80_LINE_MAX);

	printf("%s (%d failure%s)\n", failures ? "FAILED" : "k80 status: all passed", failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}

/* ---- real-time feed for the guard test ---- */
static int feed(const char *scenario)
{
	struct k80_status s;
	struct k80_inputs in;
	char buf[K80_LINE_MAX];

	k80_status_init(&s);
	stall_at = 17000;   /* after the grace period */
	for (uint32_t t = 0; t <= 120000; t += K80_STATUS_PERIOD_MS) {
		if (!strcmp(scenario, "stall") && t >= 6000)
			stall(&in, t);
		else
			booting(&in, t);
		if (!strcmp(scenario, "silent") && t >= 9500)
			pause();   /* hung: the port stays open, nothing is sent */
		printf("%s\r\n", step(&s, &in, buf));
		fflush(stdout);
		usleep(K80_STATUS_PERIOD_MS * 1000);
	}
	pause();   /* keep the port open */
	return 0;
}

int main(int argc, char **argv)
{
	if (argc > 2 && !strcmp(argv[1], "feed"))
		return feed(argv[2]);
	return unit();
}
