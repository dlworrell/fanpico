/* onewire_sim.c - host test of src/onewire_multi.c (CUBIX K80, C16)

   SPDX-License-Identifier: GPL-3.0-or-later

   Compiles the real src/onewire_multi.c against stubs/ (run_tests.sh) and
   simulates four card buses on GP12-GP15 with two probes each.
*/

#include <stdarg.h>
#include <string.h>
#include "fanpico.h"
#include "pico_1wire.h"

#define NBUS 4
#define S 2   /* slots per bus */

typedef struct simbus_t {
	uint nrom;
	uint64_t rom[8];
	float temp[8];
	bool parasite;
	bool convert_fail;
	bool read_fail;
	int joined_to;   /* -1, or the bus whose wire this one shares */
} simbus_t;

static simbus_t sim[NBUS];
static bool driven[32];
static uint64_t now_us = 1;
static int verbose = 0;
static int failures = 0;
static struct fanpico_config conf = { true, true, false };
const struct fanpico_config *cfg = &conf;

/* ---- stubs ---- */
void gpio_set_dir(uint gpio, bool out) { driven[gpio] = out; }
absolute_time_t get_absolute_time(void) { return now_us; }
void log_msg(int priority, const char *format, ...)
{
	va_list ap;
	if (!verbose) return;
	va_start(ap, format);
	printf("    log(%d): ", priority);
	vprintf(format, ap);
	printf("\n");
	va_end(ap);
}
static simbus_t *bus_of(pico_1wire_t *ctx)
{
	simbus_t *b = &sim[ctx->data_pin - ONEWIRE_PIN];
	return (b->joined_to >= 0 ? &sim[b->joined_to] : b);
}
/* the real library leaves the pin driven after every transaction */
static void touch(pico_1wire_t *ctx) { driven[ctx->data_pin] = true; }

pico_1wire_t* pico_1wire_init(int data_pin, int power_pin, bool power_polarity)
{
	(void)power_pin; (void)power_polarity;
	pico_1wire_t *c = calloc(1, sizeof(*c));
	c->data_pin = data_pin;
	touch(c);
	return c;
}
bool pico_1wire_reset_bus(pico_1wire_t *ctx) { touch(ctx); return bus_of(ctx)->nrom > 0; }
int pico_1wire_read_power_supply(pico_1wire_t *ctx, uint64_t addr, bool *present)
{
	(void)addr; touch(ctx);
	if (present) *present = !bus_of(ctx)->parasite;
	return 0;
}
int pico_1wire_search_rom(pico_1wire_t *ctx, uint64_t *list, uint size, uint *count)
{
	simbus_t *b = bus_of(ctx);
	uint n = (b->nrom < size ? b->nrom : size);
	touch(ctx);
	for (uint i = 0; i < n; i++) list[i] = b->rom[i];
	*count = n;
	return (b->nrom > size ? 2 : 0);
}
int pico_1wire_convert_temperature(pico_1wire_t *ctx, uint64_t addr, bool wait)
{
	(void)addr; (void)wait; touch(ctx);
	simbus_t *b = bus_of(ctx);
	return (b->nrom == 0 ? 1 : (b->convert_fail ? 1 : 0));
}
int pico_1wire_get_temperature(pico_1wire_t *ctx, uint64_t addr, float *t)
{
	simbus_t *b = bus_of(ctx);
	touch(ctx);
	if (b->read_fail) return 1;
	for (uint i = 0; i < b->nrom; i++)
		if (b->rom[i] == addr) { *t = b->temp[i]; return 0; }
	return 1;
}

/* ---- helpers ---- */
static struct fanpico_state st;

static void fit_probes(void)
{
	memset(sim, 0, sizeof(sim));
	for (int b = 0; b < NBUS; b++) {
		sim[b].joined_to = -1;
		sim[b].nrom = S;
		for (int i = 0; i < S; i++) {
			sim[b].rom[i] = 0x2800000000000000ULL | ((uint64_t)(b + 1) << 8) | (uint64_t)(i + 1);
			sim[b].temp[i] = 40.0f + 10 * b + i;
		}
	}
}

/* Run one full measurement cycle: step 0 plus every slot read. */
static void cycle(void)
{
	int delay;
	now_us += 15000000;
	do {
		delay = onewire_read_temps(NULL, &st);
		now_us += (uint64_t)delay * 1000;
	} while (delay < 15000);
}

static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failures++;
}

static uint status(int b) { uint s = 99; onewire_bus_info(b, NULL, &s, NULL, NULL); return s; }
static bool slot_fresh(int slot, uint64_t since) { return st.onewire_temp_updated[slot] > since; }
static bool no_pin_driven(void)
{
	for (int p = ONEWIRE_PIN; p <= ONEWIRE_PIN4; p++) if (driven[p]) return false;
	return true;
}
static bool bus_fresh(int b, uint64_t since)
{
	return slot_fresh(b * S, since) && slot_fresh(b * S + 1, since);
}
static bool bus_stale(int b, uint64_t since)
{
	return !slot_fresh(b * S, since) && !slot_fresh(b * S + 1, since);
}

int main(int argc, char **argv)
{
	uint64_t t0;
	(void)argv;
	verbose = (argc > 1);

	/* 1. boot with two probes on every card */
	fit_probes();
	setup_onewire_bus();
	check("boot: all four buses OK",
	      status(0) == ONEWIRE_BUS_OK && status(1) == ONEWIRE_BUS_OK &&
	      status(2) == ONEWIRE_BUS_OK && status(3) == ONEWIRE_BUS_OK);
	check("boot: card N's probes sit in slots 2N-1, 2N",
	      onewire_address(0) == sim[0].rom[0] && onewire_address(1) == sim[0].rom[1] &&
	      onewire_address(6) == sim[3].rom[0] && onewire_address(7) == sim[3].rom[1]);
	check("boot: no bus pin left driven", no_pin_driven());

	t0 = now_us; cycle();
	check("cycle: all 8 probes read", bus_fresh(0, t0) && bus_fresh(1, t0) && bus_fresh(2, t0) && bus_fresh(3, t0));
	check("cycle: card 3 probe B reads 61.0C", st.onewire_temp[5] == 61.0f);
	check("cycle: no bus pin left driven", no_pin_driven());

	/* 2. Em C01: card 1's data line shorted (no presence) */
	sim[0].nrom = 0;
	t0 = now_us; cycle();
	check("C01 short on bus 1, cycle 1: conversion fails, bus 1 ERROR and stale",
	      status(0) == ONEWIRE_BUS_ERROR && bus_stale(0, t0));
	check("C01 short on bus 1, cycle 1: cards 2-4 still read", bus_fresh(1, t0) && bus_fresh(2, t0) && bus_fresh(3, t0));
	t0 = now_us; cycle();
	check("C01 short on bus 1, cycle 2: rescan finds nothing, bus 1 EMPTY", status(0) == ONEWIRE_BUS_EMPTY);
	check("C01 short on bus 1: slots 1-2 emptied", onewire_address(0) == 0 && onewire_address(1) == 0);
	check("C01 short on bus 1: cards 2-4 still read", bus_fresh(1, t0) && bus_fresh(2, t0) && bus_fresh(3, t0));
	check("C01 short on bus 1: card 2 keeps slots 3-4", onewire_address(2) == sim[1].rom[0]);
	check("lookup skips empty slots: card 4 probe found in slot 8",
	      onewire_slot_of(sim[3].rom[1]) == 7);
	check("lookup: shorted card's probe not found", onewire_slot_of(0x2800000000000101ULL) == -1);

	/* 3. repaired: bus 1 recovers on the next cycle */
	fit_probes();
	t0 = now_us; cycle();
	check("repair: bus 1 OK again with its probes", status(0) == ONEWIRE_BUS_OK && onewire_address(0) == sim[0].rom[0]);
	check("repair: all 8 probes read", bus_fresh(0, t0) && bus_fresh(3, t0));

	/* 4. a parasite-powered (or fake) probe on card 3, found at power-up */
	sim[2].parasite = true;
	setup_onewire_bus();
	t0 = now_us; cycle();
	check("parasite on bus 3: bus 3 PARASITE, not read", status(2) == ONEWIRE_BUS_PARASITE && bus_stale(2, t0));
	check("parasite on bus 3: others read", bus_fresh(0, t0) && bus_fresh(1, t0) && bus_fresh(3, t0));
	sim[2].parasite = false;
	cycle();
	check("parasite fixed: bus 3 OK", status(2) == ONEWIRE_BUS_OK);

	/* 5. conversion fails on card 4: stale but addresses kept, then recovers */
	sim[3].convert_fail = true;
	t0 = now_us; cycle();
	check("convert fails on bus 4: ERROR, not read", status(3) == ONEWIRE_BUS_ERROR && bus_stale(3, t0));
	check("convert fails on bus 4: slots keep their probes", onewire_address(6) == sim[3].rom[0]);
	check("convert fails on bus 4: cards 1-3 read", bus_fresh(0, t0) && bus_fresh(2, t0));
	sim[3].convert_fail = false;
	cycle(); /* rescan restores OK */
	t0 = now_us; cycle();
	check("bus 4 recovers", status(3) == ONEWIRE_BUS_OK && bus_fresh(3, t0));

	/* 6. a read fails on card 2: that card stale, others fine */
	sim[1].read_fail = true;
	t0 = now_us; cycle();
	check("read fails on bus 2: card 2 stale, others read", bus_stale(1, t0) && bus_fresh(0, t0) && bus_fresh(3, t0));
	sim[1].read_fail = false;

	/* 7. a probe dies on card 2 and is replaced */
	sim[1].nrom = 1;
	t0 = now_us; cycle();
	check("probe gone on bus 2, cycle 1: its read fails, slot 4 stale, slot 3 read",
	      !slot_fresh(3, t0) && slot_fresh(2, t0));
	cycle();
	check("probe gone on bus 2, cycle 2: rescan empties slot 4, keeps slot 3",
	      onewire_address(3) == 0 && onewire_address(2) == sim[1].rom[0]);
	sim[1].nrom = 2; sim[1].rom[1] = 0x28000000000002AAULL;
	t0 = now_us; cycle();
	check("replacement probe takes slot 4", onewire_address(3) == 0x28000000000002AAULL && slot_fresh(3, t0));

	/* 8. three probes on card 1: first two used, bus OK */
	fit_probes();
	cycle();
	sim[0].nrom = 3; sim[0].rom[2] = 0x2800000000000103ULL; sim[0].temp[2] = 99.0f;
	setup_onewire_bus();
	check("three probes on bus 1: OK, slots 1-2 used, slot 3 still card 2",
	      status(0) == ONEWIRE_BUS_OK && onewire_address(1) == sim[0].rom[1] &&
	      onewire_address(2) == sim[1].rom[0]);

	/* 9. C15 interim jumpers still closed: buses 1 and 2 share one wire */
	fit_probes();
	sim[1].joined_to = 0;
	sim[0].nrom = 4;  /* the shared wire carries both cards' probes */
	sim[0].rom[2] = sim[1].rom[0]; sim[0].rom[3] = sim[1].rom[1];
	setup_onewire_bus();
	check("joined buses 1+2: both JOINED, slots 1-4 empty",
	      status(0) == ONEWIRE_BUS_JOINED && status(1) == ONEWIRE_BUS_JOINED &&
	      !onewire_address(0) && !onewire_address(3));
	t0 = now_us; cycle();
	check("joined buses 1+2: cards 3-4 still read", bus_fresh(2, t0) && bus_fresh(3, t0));
	check("joined buses: still JOINED after a cycle", status(0) == ONEWIRE_BUS_JOINED);
	check("joined buses: no bus pin left driven", no_pin_driven());
	sim[1].joined_to = -1;    /* jumpers opened */
	fit_probes();
	cycle();
	check("jumpers opened: all four buses OK", status(0) == ONEWIRE_BUS_OK && status(1) == ONEWIRE_BUS_OK);

	/* 10. 1-Wire disabled in config: nothing initialized */
	conf.onewire_active = false;
	setup_onewire_bus();
	check("1-Wire disabled: buses OFF", status(0) == ONEWIRE_BUS_OFF);
	conf.onewire_active = true;

	printf("%s (%d failure%s)\n", failures ? "FAILED" : "all passed",
	       failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
