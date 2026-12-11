/* host stub for contrib/cubix/pwm_boot_sim.c: RP2350 at 150 MHz */
#ifndef HARDWARE_CLOCKS_H
#define HARDWARE_CLOCKS_H
#include <stdint.h>
enum clock_index { clk_sys = 5 };
static inline uint32_t clock_get_hz(enum clock_index c) { (void)c; return 150000000; }
#endif
