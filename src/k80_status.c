/* k80_status.c - CUBIX K80 status line for the test kit's guard (C07)

   SPDX-License-Identifier: GPL-3.0-or-later

   See k80_status.h. Plain C: built into the K80 firmware and run as is by
   contrib/cubix/k80_status_test.c.
*/
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifndef K80_STATUS_HOST_TEST
#include "fanpico.h"   /* board profile: CUBIX_K80_PROFILE, K80_* settings */
#endif
#if defined(K80_STATUS_HOST_TEST) || CUBIX_K80_PROFILE
#include "k80_status.h"

void k80_status_init(struct k80_status *s)
{
	memset(s, 0, sizeof(*s));
}

void k80_status_clear(struct k80_status *s)
{
	s->healthy = false;
	s->latched = false;
	s->failing = false;
	s->fault_line[0] = 0;
}

/* append "; "-separated text, truncating safely */
static void add(char *buf, size_t len, const char *fmt, ...)
{
	size_t n = strlen(buf);
	va_list ap;

	if (n + 3 >= len)
		return;
	if (n) {
		buf[n++] = ';';
		buf[n++] = ' ';
		buf[n] = 0;
	}
	va_start(ap, fmt);
	vsnprintf(buf + n, len - n, fmt, ap);
	va_end(ap);
}

/* Every failing check, as text; returns true if one of them must trip at
 * once (a latched eFuse fault). */
static bool reasons(const struct k80_inputs *in, char *r, size_t len)
{
	bool now = false;
	int i;

	r[0] = 0;
	if (in->core1_age_ms > K80_STATUS_CORE1_MS)
		add(r, len, "core1 state %u ms old", (unsigned)in->core1_age_ms);
	if (in->efuse_supported && in->efuse_pending)
		add(r, len, "eFuse ladder PENDING");
	if (in->efuse_supported && in->efuse_latched) {
		add(r, len, "eFuse %s", in->efuse_str ? in->efuse_str : "fault");
		now = true;
	}
	for (i = 0; i < in->n_buses && i < K80_MAX_BUSES; i++)
		if (!in->bus_ok[i])
			add(r, len, "1-Wire bus %d %s", i + 1, in->bus_str[i] ? in->bus_str[i] : "not OK");
	if (in->n_probes < K80_STATUS_MIN_PROBES)
		add(r, len, "%d probes bound, %d needed", in->n_probes, K80_STATUS_MIN_PROBES);
	for (i = 0; i < in->n_probes && i < K80_MAX_PROBES; i++) {
		if (in->probe_state[i] == K80_PROBE_MISSING)
			add(r, len, "vsensor%u probe missing", in->probe_vsensor[i]);
		else if (in->probe_state[i] != K80_PROBE_FRESH)
			add(r, len, "vsensor%u probe stale", in->probe_vsensor[i]);
	}
	for (i = 0; i < in->n_fans && i < K80_MAX_FANS; i++) {
		if (!(in->populated & (1u << i)))
			continue;
		if (in->duty[i] < K80_FAN_MIN_DUTY)
			add(r, len, "fan%d at %.0f%%", i + 1, in->duty[i]);
		if (in->rpm[i] < K80_FAN_MIN_RPM || in->rpm[i] > K80_FAN_MAX_RPM)
			add(r, len, "fan%d %.0f rpm", i + 1, in->rpm[i]);
	}
	return now;
}

const char *k80_status_step(struct k80_status *s, const struct k80_inputs *in,
			    char *buf, size_t len)
{
	char r[K80_LINE_MAX - 8];
	bool at_once;

	/* Default off, including WAIT/WARN and latched FAULT. */
	s->healthy = false;
	if (s->latched) {
		snprintf(buf, len, "%s", s->fault_line);
		return buf;
	}
	at_once = reasons(in, r, sizeof(r));
	if (!r[0]) {
		size_t n;
		int i, fans = 0;

		s->failing = false;
		s->healthy = true;
		n = (size_t)snprintf(buf, len, "OK fans");
		for (i = 0; i < in->n_fans && i < K80_MAX_FANS && n < len; i++)
			if (in->populated & (1u << i))
				n += (size_t)snprintf(buf + n, len - n, "%s%.0f", fans++ ? "," : " ", in->rpm[i]);
		if (n < len)
			snprintf(buf + n, len - n, " rpm; %d probes fresh; buses OK", in->n_probes);
		return buf;
	}
	if (!s->failing) {
		s->failing = true;
		s->failing_since_ms = in->now_ms;
	}
	if (at_once || (in->now_ms >= K80_STATUS_GRACE_MS
			&& in->now_ms - s->failing_since_ms >= K80_STATUS_FAULT_MS)) {
		snprintf(s->fault_line, sizeof(s->fault_line), "FAULT %s", r);
		s->latched = true;
		snprintf(buf, len, "%s", s->fault_line);
		return buf;
	}
	snprintf(buf, len, "%s %s", in->now_ms < K80_STATUS_GRACE_MS ? "WAIT" : "WARN", r);
	return buf;
}
#endif /* CUBIX_K80_PROFILE */
