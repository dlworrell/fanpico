/* host stub for contrib/cubix/pwm_boot_sim.c: what src/pwm.c and
   src/fanpico.h need from the Pico SDK. The hardware is modelled in
   pwm_boot_sim.c. */
#ifndef PICO_STDLIB_H
#define PICO_STDLIB_H
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef unsigned int uint;
typedef uint64_t absolute_time_t;
absolute_time_t get_absolute_time(void);
static inline uint64_t to_us_since_boot(absolute_time_t t) { return t; }
static inline uint32_t to_ms_since_boot(absolute_time_t t) { return (uint32_t)(t / 1000); }
void busy_wait_us(uint64_t us);
void busy_wait_ms(uint32_t ms);
#endif
