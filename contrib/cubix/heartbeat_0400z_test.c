/* Host regression: C07 status decisions drive the real GP26 heartbeat.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "hardware/gpio.h"
#include "heartbeat_0400z.h"
#include "k80_status.h"
#include "fault_ladder_decode.h"

static uint32_t ms;
static bool level;
static unsigned edges;

absolute_time_t get_absolute_time(void) { return (uint64_t)ms * 1000; }
void gpio_init(uint pin) { assert(pin == 26); }
void gpio_set_dir(uint pin, bool out) { assert(pin == 26 && out); }
void gpio_put(uint pin, bool value)
{
    assert(pin == 26);
    if (level != value) edges++;
    level = value;
}

static void healthy(struct k80_inputs *in)
{
    memset(in, 0, sizeof(*in));
    in->now_ms = ms;
    in->efuse_supported = true;
    in->n_fans = 4;
    in->populated = 0x0f;
    in->n_buses = 4;
    in->n_probes = 8;
    for (int i = 0; i < 4; i++) {
        in->rpm[i] = 23000;
        in->duty[i] = 100;
        in->bus_ok[i] = true;
    }
}

static void evaluate(struct k80_status *s, struct k80_inputs *in)
{
    char line[K80_LINE_MAX];
    k80_status_step(s, in, line, sizeof(line));
    assert(s->healthy == (strncmp(line, "OK ", 3) == 0));
    k80_heartbeat_poll(k80_status_heartbeat_allowed(s, in->efuse_pending ? FAULT_LADDER_PENDING : in->efuse_latched));
}

static void start(struct k80_status *s, struct k80_inputs *in)
{
    ms = 20000;
    k80_status_init(s);
    k80_heartbeat_init();
    assert(!s->healthy && !level);
    ms += 50;
    k80_heartbeat_poll(k80_status_heartbeat_allowed(s, FAULT_LADDER_PENDING));
    assert(!level && !k80_heartbeat_is_running());
    healthy(in);
    evaluate(s, in);
    assert(s->healthy && level && k80_heartbeat_is_running());
    ms += 49;
    k80_heartbeat_poll(k80_status_heartbeat_allowed(s, in->efuse_pending ? FAULT_LADDER_PENDING : in->efuse_latched));
    assert(level);
    ms++;
    k80_heartbeat_poll(k80_status_heartbeat_allowed(s, in->efuse_pending ? FAULT_LADDER_PENDING : in->efuse_latched));
    assert(!level);
    ms += 50;
    k80_heartbeat_poll(k80_status_heartbeat_allowed(s, in->efuse_pending ? FAULT_LADDER_PENDING : in->efuse_latched));
    assert(level);
}

int main(void)
{
    struct k80_status s;
    struct k80_inputs in;
    for (int failure = 0; failure < 16; failure++) {
        start(&s, &in);
        if (failure < 4) in.rpm[failure] = 0;
        else if (failure == 4) for (int i = 0; i < 4; i++) in.rpm[i] = 0;
        else if (failure == 5) in.efuse_latched = 1;
        else if (failure == 6) in.bus_ok[2] = false;
        else if (failure == 7) in.probe_state[7] = K80_PROBE_MISSING;
        else if (failure == 8) in.probe_state[7] = K80_PROBE_STALE;
        else if (failure == 9) in.core1_age_ms = K80_STATUS_CORE1_MS + 1;
        else if (failure == 10) in.duty[0] = 50;
        else if (failure == 11) in.n_probes = 0;
        else if (failure == 12) in.efuse_pending = true;
        else if (failure == 13) in.efuse_latched = FAULT_LADDER_WIRING;
        else if (failure == 14) in.efuse_latched = FAULT_LADDER_INPUT;
        else in.efuse_latched = FAULT_LADDER_BRANCH | FAULT_LADDER_INPUT;
        in.now_ms = ms;
        evaluate(&s, &in);
        assert(!s.healthy && !level && !k80_heartbeat_is_running());
        unsigned stopped_edges = edges;
        ms += K80_STATUS_FAULT_MS;
        in.now_ms = ms;
        evaluate(&s, &in);
        assert(s.latched && !level);
        healthy(&in);
        evaluate(&s, &in);
        assert(!s.healthy && edges == stopped_edges);
        k80_status_clear(&s);
        assert(!s.healthy);
        k80_heartbeat_poll(s.healthy);
        assert(!level && edges == stopped_edges);
        evaluate(&s, &in);
        assert(s.healthy && k80_heartbeat_is_running());
    }

    /* Boot WAIT must not arm GP26, even before the first status report. */
    ms = 0;
    k80_status_init(&s);
    k80_heartbeat_init();
    healthy(&in);
    in.rpm[0] = 0;
    evaluate(&s, &in);
    assert(!s.healthy && !s.latched && !level);
    /* A pending GP27 reading must inhibit both health consumers even when
     * every other input is healthy, including CLEAR and boot transitions. */
    k80_status_init(&s);
    k80_heartbeat_init();
    healthy(&in);
    in.efuse_pending = true;
    evaluate(&s, &in);
    assert(!s.healthy && !s.latched && !level);
    k80_status_clear(&s);
    evaluate(&s, &in);
    assert(!s.healthy && !level);
    in.efuse_pending = false;
    ms += 50;
    in.now_ms = ms;
    evaluate(&s, &in);
    assert(s.healthy && k80_heartbeat_is_running());
    /* New fault snapshots must inhibit pulses before the next 500 ms C07
     * evaluation. Exercise the same recipient predicate as fanpico.c. */
    const uint8_t faults[] = {
        FAULT_LADDER_PENDING, FAULT_LADDER_WIRING, FAULT_LADDER_BRANCH,
        FAULT_LADDER_INPUT, FAULT_LADDER_BRANCH | FAULT_LADDER_INPUT
    };
    for (unsigned i = 0; i < sizeof(faults) / sizeof(faults[0]); ++i) {
        start(&s, &in);
        assert(s.healthy);
        k80_heartbeat_poll(k80_status_heartbeat_allowed(&s, faults[i]));
        assert(!level && !k80_heartbeat_is_running());
    }
    puts("GP26: boot, 10 Hz, sixteen fault scenarios, five new-snapshot checks, latch and clear passed");
    return 0;
}
