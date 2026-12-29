#include "boards/0400Z_K80.h"
#include "heartbeat_0400z.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"

static bool     g_level       = false;
static bool     g_running     = false;
static uint32_t g_last_toggle = 0;

void k80_heartbeat_init(void)
{
    gpio_init(HEARTBEAT_PIN_RESERVED);
    gpio_set_dir(HEARTBEAT_PIN_RESERVED, GPIO_OUT);
    gpio_put(HEARTBEAT_PIN_RESERVED, 0); /* R58 (1k to GND) also keeps WDI low on reset */
    g_level       = false;
    g_running     = false;
    g_last_toggle = to_ms_since_boot(get_absolute_time());
}

void k80_heartbeat_poll(bool system_healthy)
{
    if (!system_healthy) {
        /* Fail-safe: stop toggling and hold low so U31 (TPS3823A-33DBVR)
         * drops SAFE-01 within its 0.8-2.6 s timeout window. */
        if (g_level) {
            g_level = false;
            gpio_put(HEARTBEAT_PIN_RESERVED, 0);
        }
        g_running = false;
        return;
    }

    uint32_t now_ms = to_ms_since_boot(get_absolute_time());
    g_running = true;

    if ((uint32_t)(now_ms - g_last_toggle) >= K80_HEARTBEAT_HALF_PERIOD_MS) {
        g_level = !g_level;
        gpio_put(HEARTBEAT_PIN_RESERVED, g_level ? 1 : 0);
        g_last_toggle = now_ms;
    }
}

bool k80_heartbeat_is_running(void)
{
    return g_running;
}
