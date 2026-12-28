/* host stub for contrib/cubix/onewire_sim.c only */
#ifndef STUB_PICO_STDLIB_H
#define STUB_PICO_STDLIB_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
typedef unsigned int uint;
typedef uint64_t absolute_time_t;
#define GPIO_IN  false
#define GPIO_OUT true
void gpio_set_dir(uint gpio, bool out);
absolute_time_t get_absolute_time(void);
static inline absolute_time_t from_us_since_boot(uint64_t us) { return us; }
#endif
