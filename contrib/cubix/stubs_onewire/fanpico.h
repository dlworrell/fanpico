/* host stub for contrib/cubix/onewire_sim.c only: what src/onewire_multi.c
   needs, with the 0400Z_K80 bus settings. */
#ifndef FANPICO_H
#define FANPICO_H 1
#include <stdio.h>
#include "pico/stdlib.h"

#define ONEWIRE_SUPPORT    1
#define ONEWIRE_MAX_COUNT  8
#define ONEWIRE_BUS_COUNT  4
#define ONEWIRE_PIN        12
#define ONEWIRE_PIN2       13
#define ONEWIRE_PIN3       14
#define ONEWIRE_PIN4       15

enum { LOG_ERR = 3, LOG_NOTICE = 5, LOG_INFO = 6, LOG_DEBUG = 7 };
void log_msg(int priority, const char *format, ...);

struct fanpico_config { bool onewire_active; bool spi_active; bool serial_active; };
extern const struct fanpico_config *cfg;

struct fanpico_state {
	float onewire_temp[ONEWIRE_MAX_COUNT];
	absolute_time_t onewire_temp_updated[ONEWIRE_MAX_COUNT];
};

enum onewire_bus_status {
	ONEWIRE_BUS_OFF = 0, ONEWIRE_BUS_OK = 1, ONEWIRE_BUS_EMPTY = 2,
	ONEWIRE_BUS_PARASITE = 3, ONEWIRE_BUS_ERROR = 4, ONEWIRE_BUS_JOINED = 5,
};
void setup_onewire_bus();
void onewire_scan_bus();
int onewire_read_temps(struct fanpico_config *config, struct fanpico_state *state);
uint64_t onewire_address(uint sensor);
int onewire_slot_of(uint64_t addr);
int onewire_bus_info(uint bus, int *pin, uint *status, uint *found, uint32_t *failures);
const char *onewire_bus_status_str(uint status);
#endif
