/* fault_ladder.c
   CUBIX K80: read the eFuse fault ladder, debounce it and latch faults.

   SPDX-License-Identifier: GPL-3.0-or-later

   Runs on core1 (fault_ladder_update) next to the temperature sensors,
   so it never competes with get_temperature() for the ADC.

   Rules:
   - A new reading must repeat FAULT_LADDER_DEBOUNCE times in a row before
     fault_now changes.
   - Until the first debounced reading, fault_now is FAULT_LADDER_PENDING,
     which consumers (C07) must treat as "not proven healthy".
   - Every bit that appears in fault_now is copied into fault_latched.
   - SYS:FAULTS:CLEAR removes a latched bit only once that fault is no
     longer present. An active fault can't be cleared.
   - With FAULT_LADDER_R_SENSE, the same reading says whether the Cubix's
     12 V is present. That is kept apart from the faults, in cubix_power.
     A loose sense wire looks the same as "off", so OFF is reported only
     if the 12 V has been seen since boot, and OFF,UNPROVEN otherwise. A
     wire that comes loose while the Cubix runs still reads OFF.
*/

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"

#include "fanpico.h"

#if FAULT_LADDER_SUPPORT

#ifndef FAULT_LADDER_R_SENSE
#define FAULT_LADDER_R_SENSE 0.0f   /* no Cubix 12 V sense on this board */
#endif

static struct fault_ladder_table ladder_table;
static uint8_t candidate = FAULT_LADDER_PENDING;
static uint8_t candidate_count = 0;
static volatile bool clear_requested = false;
static bool power_seen = false;


static const char *bit_names[8] = {
	"BRANCH", "INPUT", NULL, NULL, NULL, NULL, "WIRING", "PENDING"
};

const char *fault_ladder_str(uint8_t bits, char *buf, size_t len)
{
	size_t used = 0;

	if (!buf || len < 2)
		return "";
	buf[0] = 0;
	if (!bits) {
		snprintf(buf, len, "NONE");
		return buf;
	}
	for (int i = 0; i < 8; i++) {
		if (!(bits & (1 << i)) || !bit_names[i])
			continue;
		int n = snprintf(buf + used, len - used, "%s%s", (used ? "," : ""), bit_names[i]);
		if (n < 0 || (size_t)n >= len - used)
			break;
		used += n;
	}
	return buf;
}

const char *cubix_power_str(uint8_t power)
{
	static const char *names[] = { "UNKNOWN", "ON", "OFF,UNPROVEN", "OFF" };

	return names[power <= CUBIX_POWER_OFF ? power : CUBIX_POWER_UNKNOWN];
}

static uint8_t power_from_code(uint8_t code)
{
	if (FAULT_LADDER_R_SENSE <= 0.0f || (code & (FAULT_LADDER_WIRING | FAULT_LADDER_PENDING)))
		return CUBIX_POWER_UNKNOWN;
	if (!(code & FAULT_LADDER_POWER_OFF)) {
		power_seen = true;
		return CUBIX_POWER_ON;
	}
	return power_seen ? CUBIX_POWER_OFF : CUBIX_POWER_OFF_UNPROVEN;
}

void fault_ladder_init()
{
	adc_gpio_init(FAULT_LADDER_PIN);
	fault_ladder_table_init(&ladder_table,
				FAULT_LADDER_R_PULLUP, FAULT_LADDER_R_BASE,
				FAULT_LADDER_R_BRANCH, FAULT_LADDER_R_INPUT,
				FAULT_LADDER_R_SENSE, FAULT_LADDER_WINDOW_FRACTION);
	log_msg(LOG_NOTICE, "Fault ladder: GPIO%d, nominal %.3f/%.3f/%.3f/%.3f, window +/-%.3f (fraction of VREF)",
		FAULT_LADDER_PIN,
		ladder_table.nominal[0], ladder_table.nominal[1],
		ladder_table.nominal[2], ladder_table.nominal[3],
		ladder_table.window);
}

void fault_ladder_request_clear()
{
	clear_requested = true;
}

static float read_ratio()
{
	uint32_t raw = 0;

	adc_select_input(FAULT_LADDER_ADC);
	for (int i = 0; i < FAULT_LADDER_SAMPLES; i++)
		raw += adc_read();

	return (float)raw / ((float)FAULT_LADDER_SAMPLES * (float)ADC_MAX_VALUE);
}

void fault_ladder_update(struct fanpico_state *state)
{
	char now_s[48], prev_s[48];
	float ratio = read_ratio();
	uint8_t code = fault_ladder_decode(&ladder_table, ratio);

	state->fault_ratio = ratio;

	if (code == candidate) {
		if (candidate_count < FAULT_LADDER_DEBOUNCE)
			candidate_count++;
	} else {
		candidate = code;
		candidate_count = 1;
	}

	if (candidate_count >= FAULT_LADDER_DEBOUNCE) {
		uint8_t faults = candidate & ~FAULT_LADDER_POWER_OFF;
		uint8_t power = power_from_code(candidate);

		if (state->fault_now != faults) {
			fault_ladder_str(state->fault_now, prev_s, sizeof(prev_s));
			fault_ladder_str(faults, now_s, sizeof(now_s));
			log_msg(faults ? LOG_ERR : LOG_NOTICE,
				"Fault ladder: %s --> %s (reading %.3f of VREF)",
				prev_s, now_s, ratio);
			state->fault_now = faults;
		}
		if (state->cubix_power != power) {
			log_msg(LOG_NOTICE, "Cubix 12 V: %s --> %s",
				cubix_power_str(state->cubix_power), cubix_power_str(power));
			state->cubix_power = power;
		}
	}

	if (!(state->fault_now & FAULT_LADDER_PENDING))
		state->fault_latched |= state->fault_now;

	if (clear_requested) {
		uint8_t keep = state->fault_latched & state->fault_now;

		clear_requested = false;
		fault_ladder_str(state->fault_latched, prev_s, sizeof(prev_s));
		fault_ladder_str(keep, now_s, sizeof(now_s));
		log_msg(LOG_NOTICE, "Fault ladder: clear requested, latched %s --> %s",
			prev_s, now_s);
		state->fault_latched = keep;
	}
}

#endif /* FAULT_LADDER_SUPPORT */
