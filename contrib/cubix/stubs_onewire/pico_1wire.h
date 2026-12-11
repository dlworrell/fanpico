/* host stub for contrib/cubix/onewire_sim.c only: the pico_1wire calls
   that src/onewire_multi.c uses, backed by simulated buses. */
#ifndef STUB_PICO_1WIRE_H
#define STUB_PICO_1WIRE_H
#include "pico/stdlib.h"
typedef struct pico_1wire_t { int data_pin; } pico_1wire_t;
pico_1wire_t* pico_1wire_init(int data_pin, int power_pin, bool power_polarity);
bool pico_1wire_reset_bus(pico_1wire_t *ctx);
int pico_1wire_read_power_supply(pico_1wire_t *ctx, uint64_t addr, bool *present);
int pico_1wire_search_rom(pico_1wire_t *ctx, uint64_t *addr_list, uint addr_list_size, uint *devices_found);
int pico_1wire_convert_temperature(pico_1wire_t *ctx, uint64_t addr, bool wait);
int pico_1wire_get_temperature(pico_1wire_t *ctx, uint64_t addr, float *temperature);
#endif
