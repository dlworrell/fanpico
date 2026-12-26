/* host stub for contrib/cubix/fault_ladder_sim.c only: just what
   src/fault_ladder.c needs, with the 0804D_K80 ladder values. */
#ifndef FANPICO_H
#define FANPICO_H 1
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define FAULT_LADDER_SUPPORT          1
#define FAULT_LADDER_PIN              27
#define FAULT_LADDER_ADC              1
#define FAULT_LADDER_R_PULLUP         2000.0f
#define FAULT_LADDER_R_BASE           20000.0f
#define FAULT_LADDER_R_BRANCH         2490.0f
#define FAULT_LADDER_R_INPUT          4990.0f
#define FAULT_LADDER_WINDOW_FRACTION  0.40f
#define FAULT_LADDER_SAMPLES          16
#define FAULT_LADDER_DEBOUNCE         3
#define FAULT_LADDER_INTERVAL_MS      100
#include "fault_ladder_decode.h"

#define ADC_MAX_VALUE (1 << 12)
enum { LOG_ERR = 3, LOG_NOTICE = 5 };
void log_msg(int priority, const char *format, ...);

struct fanpico_state {
	uint8_t fault_now;
	uint8_t fault_latched;
	float fault_ratio;
	uint8_t cubix_power;
};

void fault_ladder_init();
void fault_ladder_update(struct fanpico_state *state);
void fault_ladder_request_clear();
const char *fault_ladder_str(uint8_t bits, char *buf, size_t len);
const char *cubix_power_str(uint8_t power);
#endif
