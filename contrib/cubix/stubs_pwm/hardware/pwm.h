/* host stub for contrib/cubix/pwm_boot_sim.c (modelled there) */
#ifndef HARDWARE_PWM_H
#define HARDWARE_PWM_H
#include "pico/stdlib.h"
typedef struct { bool phase_correct; float clkdiv; uint16_t top; int div_mode; } pwm_config;
enum pwm_chan { PWM_CHAN_A = 0, PWM_CHAN_B = 1 };
enum pwm_clkdiv_mode { PWM_DIV_FREE_RUNNING = 0, PWM_DIV_B_HIGH = 1 };
pwm_config pwm_get_default_config(void);
void pwm_config_set_clkdiv(pwm_config *c, float div);
void pwm_config_set_clkdiv_mode(pwm_config *c, enum pwm_clkdiv_mode mode);
void pwm_config_set_phase_correct(pwm_config *c, bool phase_correct);
void pwm_config_set_wrap(pwm_config *c, uint16_t wrap);
uint pwm_gpio_to_slice_num(uint gpio);
uint pwm_gpio_to_channel(uint gpio);
void pwm_init(uint slice_num, pwm_config *c, bool start);
void pwm_set_gpio_level(uint gpio, uint16_t level);
void pwm_set_enabled(uint slice_num, bool enabled);
void pwm_set_counter(uint slice_num, uint16_t c);
uint16_t pwm_get_counter(uint slice_num);
#endif
