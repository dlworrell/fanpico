/* onewire_multi.c
   CUBIX K80 (C16): several independent 1-Wire buses, one per card.

   SPDX-License-Identifier: GPL-3.0-or-later

   Used instead of onewire.c when a board defines ONEWIRE_BUS_COUNT > 1.

   Rules:
   - Fixed slots: bus b owns sensor slots b*S .. b*S+S-1, where
     S = ONEWIRE_MAX_COUNT / ONEWIRE_BUS_COUNT. A fault on one bus never
     moves another bus's probes to different slots.
   - A bus that is shorted, empty, has a parasite-powered device or fails
     a command is set aside; the other buses keep being read. Its probes
     stop updating, so their vsensors go stale and report default_temp
     (ONEWIRE_STALE_USES_DEFAULT, C03).
   - Any bus that is not OK, has fewer probes than slots, or had a failed
     read is rescanned at the start of the next measurement cycle, so it
     recovers once repaired and finds a replaced probe.
   - If the same probe appears on two buses (the C15 interim solder
     jumpers still closed), both buses are marked JOINED and not read.
   - Every bus pin is returned to input after each library call: the
     library leaves the pin driven high after a write, which would fight
     another bus if the wires were ever joined.
*/

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "pico/stdlib.h"
#include "pico_1wire.h"

#include "fanpico.h"

#if ONEWIRE_SUPPORT && ONEWIRE_BUS_COUNT > 1

#define SLOTS_PER_BUS (ONEWIRE_MAX_COUNT / ONEWIRE_BUS_COUNT)

static_assert(ONEWIRE_MAX_COUNT % ONEWIRE_BUS_COUNT == 0,
	      "ONEWIRE_MAX_COUNT must divide evenly between the buses");
static_assert(ONEWIRE_BUS_COUNT <= 4, "at most 4 buses supported");

typedef struct onewire_bus_t {
	pico_1wire_t *ctx;
	int pin;
	uint8_t status;     /* ONEWIRE_BUS_* */
	uint8_t found;      /* devices seen by the last search (may exceed slots) */
	uint32_t failures;  /* failed commands since boot */
	bool rescan;        /* a read failed: search this bus again next cycle */
} onewire_bus_t;

static onewire_bus_t buses[ONEWIRE_BUS_COUNT];
static uint64_t slot_addr[ONEWIRE_MAX_COUNT];

static const int bus_pins[4] = {
	ONEWIRE_PIN,
#if ONEWIRE_BUS_COUNT > 1
	ONEWIRE_PIN2,
#else
	-1,
#endif
#if ONEWIRE_BUS_COUNT > 2
	ONEWIRE_PIN3,
#else
	-1,
#endif
#if ONEWIRE_BUS_COUNT > 3
	ONEWIRE_PIN4,
#else
	-1,
#endif
};

static const char *status_names[] = {
	"OFF", "OK", "EMPTY", "PARASITE", "ERROR", "JOINED"
};


const char *onewire_bus_status_str(uint status)
{
	return (status < sizeof(status_names) / sizeof(status_names[0]) ?
		status_names[status] : "?");
}

uint64_t onewire_address(uint sensor)
{
	if (sensor >= ONEWIRE_MAX_COUNT)
		return 0;
	return slot_addr[sensor];
}

int onewire_slot_of(uint64_t addr)
{
	if (!addr)
		return -1;
	/* Empty slots do not end the table: a missing probe on one card
	 * must not hide the probes on the cards after it. */
	for (int i = 0; i < ONEWIRE_MAX_COUNT; i++) {
		if (slot_addr[i] == addr)
			return i;
	}
	return -1;
}

int onewire_bus_info(uint bus, int *pin, uint *status, uint *found, uint32_t *failures)
{
	if (bus >= ONEWIRE_BUS_COUNT)
		return -1;
	if (pin)
		*pin = buses[bus].pin;
	if (status)
		*status = buses[bus].status;
	if (found)
		*found = buses[bus].found;
	if (failures)
		*failures = buses[bus].failures;
	return 0;
}


/* Return every bus pin to input, so no idle bus is left driving. */
static void release_pins()
{
	for (int b = 0; b < ONEWIRE_BUS_COUNT; b++) {
		if (buses[b].ctx)
			gpio_set_dir(buses[b].pin, GPIO_IN);
	}
}

static void invalidate_slot(struct fanpico_state *state, int slot)
{
	if (!state)
		return;
	state->onewire_temp[slot] = 0.0;
	state->onewire_temp_updated[slot] = from_us_since_boot(0);
}

static void set_bus_status(int b, uint status)
{
	if (buses[b].status == status)
		return;
	log_msg(status == ONEWIRE_BUS_OK ? LOG_NOTICE : LOG_ERR,
		"1-Wire bus%d (GPIO%d): %s --> %s", b + 1, buses[b].pin,
		onewire_bus_status_str(buses[b].status),
		onewire_bus_status_str(status));
	buses[b].status = status;
}

/* Store a bus's addresses in its slots; invalidate any slot that changes. */
static void assign_slots(struct fanpico_state *state, int b, const uint64_t *addr, uint count)
{
	for (int i = 0; i < SLOTS_PER_BUS; i++) {
		int slot = b * SLOTS_PER_BUS + i;
		uint64_t a = (addr && (uint)i < count ? addr[i] : 0);

		if (slot_addr[slot] != a) {
			if (a)
				log_msg(LOG_INFO, "1-Wire bus%d slot%d: %016llx",
					b + 1, slot + 1, a);
			else
				log_msg(LOG_INFO, "1-Wire bus%d slot%d: empty (was %016llx)",
					b + 1, slot + 1, slot_addr[slot]);
			slot_addr[slot] = a;
			invalidate_slot(state, slot);
		}
	}
}

/* Result of scanning one bus, held until all rescans are compared. */
typedef struct scan_result_t {
	bool scanned;
	uint8_t status;
	uint8_t found;
	uint64_t addr[SLOTS_PER_BUS];
} scan_result_t;

static void scan_bus(int b, scan_result_t *r)
{
	uint64_t found[ONEWIRE_MAX_COUNT];
	uint count = 0;
	bool psu = false;
	int res;

	memset(r, 0, sizeof(*r));
	if (!buses[b].ctx)
		return;
	r->scanned = true;

	if (!pico_1wire_reset_bus(buses[b].ctx)) {
		release_pins();
		r->status = ONEWIRE_BUS_EMPTY;
		return;
	}

	res = pico_1wire_read_power_supply(buses[b].ctx, 0, &psu);
	release_pins();
	if (res || !psu) {
		/* Probes must be externally powered (3-wire); a device asking
		 * for parasite power is miswired or not a genuine DS18B20. */
		if (res)
			buses[b].failures++;
		r->status = (res ? ONEWIRE_BUS_ERROR : ONEWIRE_BUS_PARASITE);
		return;
	}

	res = pico_1wire_search_rom(buses[b].ctx, found, ONEWIRE_MAX_COUNT, &count);
	release_pins();
	if (res && res != 2) {
		buses[b].failures++;
		r->status = ONEWIRE_BUS_ERROR;
		return;
	}

	r->found = count;
	for (int i = 0; i < SLOTS_PER_BUS && i < (int)count; i++)
		r->addr[i] = found[i];
	r->status = (count ? ONEWIRE_BUS_OK : ONEWIRE_BUS_EMPTY);
}

/* Address a bus will hold after this round: the new scan if it was
 * rescanned, otherwise what its slots hold now. */
static uint64_t next_addr(const scan_result_t *r, int b, int i)
{
	if (r[b].scanned)
		return (r[b].status == ONEWIRE_BUS_OK ? r[b].addr[i] : 0);
	return slot_addr[b * SLOTS_PER_BUS + i];
}

/* Rescan the buses in 'which', check for joined buses, then commit. */
static void rescan(struct fanpico_state *state, const bool *which)
{
	scan_result_t r[ONEWIRE_BUS_COUNT];
	bool joined[ONEWIRE_BUS_COUNT] = { false };

	for (int b = 0; b < ONEWIRE_BUS_COUNT; b++) {
		if (which[b])
			scan_bus(b, &r[b]);
		else
			memset(&r[b], 0, sizeof(r[b]));
	}

	/* The same probe on two buses means the buses are wired together
	 * (the C15 interim solder jumpers still closed). */
	for (int bi = 0; bi < ONEWIRE_BUS_COUNT; bi++) {
		for (int bj = bi + 1; bj < ONEWIRE_BUS_COUNT; bj++) {
			if (!r[bi].scanned && !r[bj].scanned)
				continue;
			for (int i = 0; i < SLOTS_PER_BUS; i++) {
				for (int j = 0; j < SLOTS_PER_BUS; j++) {
					uint64_t a = next_addr(r, bi, i);
					if (a && a == next_addr(r, bj, j))
						joined[bi] = joined[bj] = true;
				}
			}
		}
	}

	for (int b = 0; b < ONEWIRE_BUS_COUNT; b++) {
		if (joined[b]) {
			if (buses[b].status != ONEWIRE_BUS_JOINED)
				log_msg(LOG_ERR, "1-Wire bus%d sees a probe that another bus also sees: buses joined (open the interim solder jumpers)",
					b + 1);
			buses[b].found = (r[b].scanned ? r[b].found : buses[b].found);
			assign_slots(state, b, NULL, 0);
			set_bus_status(b, ONEWIRE_BUS_JOINED);
			continue;
		}
		if (!r[b].scanned)
			continue;
		if (r[b].found != buses[b].found)
			log_msg(LOG_INFO, "1-Wire bus%d: %u device(s) found", b + 1, r[b].found);
		if (r[b].found > SLOTS_PER_BUS && r[b].found != buses[b].found)
			log_msg(LOG_NOTICE, "1-Wire bus%d: %u devices, only the first %d are used",
				b + 1, r[b].found, SLOTS_PER_BUS);
		buses[b].found = r[b].found;
		buses[b].rescan = false;
		assign_slots(state, b, (r[b].status == ONEWIRE_BUS_OK ? r[b].addr : NULL),
			     SLOTS_PER_BUS);
		set_bus_status(b, r[b].status);
	}
}

static bool needs_rescan(int b)
{
	return (buses[b].ctx && (buses[b].status != ONEWIRE_BUS_OK
				 || buses[b].found < SLOTS_PER_BUS
				 || buses[b].rescan));
}

void onewire_scan_bus()
{
	bool all[ONEWIRE_BUS_COUNT];

	/* Called at setup on core0, before core1 has a state copy. */
	for (int b = 0; b < ONEWIRE_BUS_COUNT; b++)
		all[b] = true;
	rescan(NULL, all);
}

int onewire_read_temps(struct fanpico_config *config, struct fanpico_state *state)
{
	static uint step = 0;
	static uint sensor = 0;
	bool which[ONEWIRE_BUS_COUNT];
	bool any_rescan = false;
	bool any_ok = false;
	float temp;
	int res;

	(void)config;

	if (step > 1)
		step = 0;

	if (step == 0) {
		/* Rescan any bus that is not healthy, then start conversions. */
		for (int b = 0; b < ONEWIRE_BUS_COUNT; b++) {
			which[b] = needs_rescan(b);
			any_rescan |= which[b];
		}
		if (any_rescan)
			rescan(state, which);

		for (int b = 0; b < ONEWIRE_BUS_COUNT; b++) {
			if (!buses[b].ctx || buses[b].status != ONEWIRE_BUS_OK)
				continue;
			res = pico_1wire_convert_temperature(buses[b].ctx, 0, false);
			release_pins();
			if (res) {
				buses[b].failures++;
				set_bus_status(b, ONEWIRE_BUS_ERROR);
				continue;
			}
			any_ok = true;
		}
		if (!any_ok) {
			step = 2;
			return 15000;
		}
		log_msg(LOG_DEBUG, "1-Wire: temperature conversion started");
		sensor = 0;
		step = 1;
		return 1000; /* conversion takes up to 750 ms */
	}

	/* step 1: read one slot per call */
	while (sensor < ONEWIRE_MAX_COUNT) {
		int b = sensor / SLOTS_PER_BUS;
		uint s = sensor++;

		if (!slot_addr[s] || buses[b].status != ONEWIRE_BUS_OK)
			continue;

		res = pico_1wire_get_temperature(buses[b].ctx, slot_addr[s], &temp);
		release_pins();
		if (res) {
			buses[b].failures++;
			buses[b].rescan = true;
			log_msg(LOG_INFO, "1-Wire bus%d slot%u: cannot get temperature: %d",
				b + 1, s + 1, res);
		} else {
			log_msg(LOG_DEBUG, "1-Wire bus%d slot%u: temperature %5.1fC",
				b + 1, s + 1, temp);
			state->onewire_temp[s] = temp;
			state->onewire_temp_updated[s] = get_absolute_time();
		}
		return 100; /* 100 ms between sensor reads */
	}

	step = 2;
	return 15000; /* 15 s between measurement cycles */
}

void setup_onewire_bus()
{
	memset(buses, 0, sizeof(buses));
	memset(slot_addr, 0, sizeof(slot_addr));

	if (!cfg->onewire_active) {
		log_msg(LOG_INFO, "1-Wire Bus disabled");
		return;
	}

	log_msg(LOG_NOTICE, "Initializing %d 1-Wire buses...", ONEWIRE_BUS_COUNT);
	for (int b = 0; b < ONEWIRE_BUS_COUNT; b++) {
		buses[b].pin = bus_pins[b];
		buses[b].status = ONEWIRE_BUS_OFF;
		buses[b].ctx = pico_1wire_init(bus_pins[b], -1, true);
		release_pins();
		if (!buses[b].ctx) {
			log_msg(LOG_ERR, "1-Wire bus%d (GPIO%d) initialization failed!",
				b + 1, bus_pins[b]);
			continue;
		}
	}
	onewire_scan_bus();
}

#endif /* ONEWIRE_SUPPORT && ONEWIRE_BUS_COUNT > 1 */
