/* k80_status.h - CUBIX K80 status line for the test kit's guard (C07)

   SPDX-License-Identifier: GPL-3.0-or-later

   llm.asm's scripts/k80/guard.sh reads the controller's USB serial port:
   - a line that starts with OK must arrive at least every fan_heartbeat_s
     seconds (1 to 60, GATE.TXT), or the guard switches the machine off;
   - one line that starts with FAULT switches it off at once.

   This module decides which line to send. It is plain C (no SDK), so the
   host test runs it as is; fanpico.c fills in the inputs and prints the
   line every K80_STATUS_PERIOD_MS.

   OK is sent only while every check passes:
   - core1 (sensors, tach, fan outputs) is still publishing its state;
   - the eFuse ladder has a valid reading and no fault is latched (C13);
   - every 1-Wire bus reports OK (C16);
   - at least K80_STATUS_MIN_PROBES probes are bound, and every bound
     probe is present and fresh (read within its vsensor timeout);
   - every populated fan is commanded at least K80_FAN_MIN_DUTY and its
     tach reads between K80_FAN_MIN_RPM and K80_FAN_MAX_RPM.

   A failing check gives, in order:
   - WAIT <reasons> during the first K80_STATUS_GRACE_MS after boot (fans
     spinning up, first probe reads);
   - WARN <reasons> while it has failed for less than K80_STATUS_FAULT_MS;
   - FAULT <reasons> after that. A latched eFuse fault gives FAULT at once,
     even during the grace period.
   WAIT and WARN lines are for people: the guard ignores them, and the
   missing OK lines trip it after fan_heartbeat_s.

   FAULT is latched: the same FAULT line repeats until SYS:FAULTS:CLEAR or
   a reboot, so a guard started later still sees it.
*/
#ifndef K80_STATUS_H
#define K80_STATUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef K80_STATUS_PERIOD_MS
#define K80_STATUS_PERIOD_MS  500     /* twice per second: margin for fan_heartbeat_s=1 */
#endif
#ifndef K80_STATUS_GRACE_MS
#define K80_STATUS_GRACE_MS   15000   /* after boot: spin-up, first probe reads */
#endif
#ifndef K80_STATUS_FAULT_MS
#define K80_STATUS_FAULT_MS   3000    /* a check failing this long is a FAULT */
#endif
#ifndef K80_STATUS_CORE1_MS
#define K80_STATUS_CORE1_MS   2000    /* core1 state older than this: stalled */
#endif
#ifndef K80_STATUS_FANS
#define K80_STATUS_FANS       0x0f    /* populated fan outputs (bit 0 = fan1) */
#endif
#ifndef K80_FAN_MIN_DUTY
#define K80_FAN_MIN_DUTY      90      /* percent; the K80 profiles run at 100 */
#endif
#ifndef K80_FAN_MIN_RPM
#define K80_FAN_MIN_RPM       15000   /* Delta FFB0412UHN-SP4Z: 23,000 +/-8% rpm at 100% */
#endif
#ifndef K80_FAN_MAX_RPM
#define K80_FAN_MAX_RPM       28000   /* above this the tach reading is not believable */
#endif
#ifndef K80_STATUS_MIN_PROBES
#define K80_STATUS_MIN_PROBES 1       /* bound 1-Wire probes required */
#endif

#define K80_MAX_FANS   8
#define K80_MAX_BUSES  4
#define K80_MAX_PROBES 8
#define K80_LINE_MAX   200

enum k80_probe_state { K80_PROBE_FRESH = 0, K80_PROBE_MISSING = 1, K80_PROBE_STALE = 2 };

struct k80_inputs {
	uint32_t now_ms;               /* time since boot */
	uint32_t core1_age_ms;         /* age of the newest state from core1 */
	bool efuse_supported;
	bool efuse_pending; /* no valid debounced ladder reading yet */
	uint8_t efuse_latched;         /* FAULT_LADDER_* bits */
	const char *efuse_str;         /* those bits as text, e.g. "BRANCH" */
	int n_fans;
	uint8_t populated;             /* bit i: fan i+1 is fitted */
	float duty[K80_MAX_FANS];      /* commanded, percent */
	float rpm[K80_MAX_FANS];       /* measured */
	int n_buses;
	bool bus_ok[K80_MAX_BUSES];
	const char *bus_str[K80_MAX_BUSES];
	int n_probes;                  /* bound probes */
	uint8_t probe_vsensor[K80_MAX_PROBES];   /* 1-based vsensor number */
	uint8_t probe_state[K80_MAX_PROBES];     /* enum k80_probe_state */
};

struct k80_status {
	bool healthy; /* true only after the latest complete OK evaluation */
	bool latched;
	bool failing;
	uint32_t failing_since_ms;
	char fault_line[K80_LINE_MAX];
};

/* A newly copied nonzero ladder state may arrive between C07 reports.
 * GP26 must not keep the hardware watchdog alive on the older OK decision. */
static inline bool k80_status_heartbeat_allowed(const struct k80_status *s,
                                                 uint8_t fault_now)
{
	return s->healthy && fault_now == 0;
}

void k80_status_init(struct k80_status *s);

/* Next line to send (no newline), written to buf and returned. */
const char *k80_status_step(struct k80_status *s, const struct k80_inputs *in,
			    char *buf, size_t len);

/* SYS:FAULTS:CLEAR: drop a latched FAULT. The checks start again at once
 * (no grace period); a fault still present comes back after
 * K80_STATUS_FAULT_MS. */
void k80_status_clear(struct k80_status *s);

#endif
