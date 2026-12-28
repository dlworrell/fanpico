/* host stub for contrib/cubix/pwm_boot_sim.c (modelled there) */
#ifndef HARDWARE_GPIO_H
#define HARDWARE_GPIO_H
#include "pico/stdlib.h"
enum gpio_function { GPIO_FUNC_NULL = 0x1f, GPIO_FUNC_SIO = 5, GPIO_FUNC_PWM = 4 };
#define GPIO_OUT 1
#define GPIO_IN  0
void gpio_init(uint gpio);
void gpio_set_dir(uint gpio, bool out);
void gpio_put(uint gpio, bool value);
void gpio_set_function(uint gpio, enum gpio_function fn);
#endif
