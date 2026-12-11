/* netlink.h
   CUBIX K80 (C18): IP link to an external Wi-Fi module over a UART (PPP).

   SPDX-License-Identifier: GPL-3.0-or-later

   The RP2350 runs lwIP and is the PPP client. The Wi-Fi module (an ESP32
   running the bridge firmware, C20) is the PPP server and routes between
   the PPP link and Wi-Fi. TLS and SSH keys stay on the RP2350; the module
   only ever forwards encrypted traffic (C19 moves HTTPS/SSH onto this link).
*/

#ifndef FANPICO_NETLINK_H
#define FANPICO_NETLINK_H 1

#include <stdint.h>
#include <stdbool.h>

enum netlink_state {
	NETLINK_OFF = 0,     /* not started */
	NETLINK_CONNECTING,  /* PPP negotiating */
	NETLINK_UP,          /* IP address assigned by the module */
	NETLINK_WAIT,        /* link lost or refused; retrying after a back-off */
};

struct netlink_status {
	enum netlink_state state;
	uint32_t local_ip;   /* network byte order, 0 when not up */
	uint32_t peer_ip;
	uint32_t ups;        /* times the link came up */
	uint32_t drops;      /* times the link went down or failed to come up */
	int last_error;      /* lwIP PPPERR_* of the last failure */
	uint32_t retry_ms;   /* current back-off */
};

void netlink_init(void);
void netlink_poll(void);
void netlink_get_status(struct netlink_status *st);
const char *netlink_state_str(enum netlink_state s);

/* lwIP is not thread-safe. Every lwIP call outside netlink_poll() must be
 * made between these (recursive; the cyw43_arch_lwip_begin()/end() calls
 * in Fanpico and its libraries map to them, see netlink_compat/). */
void netlink_lwip_lock(void);
void netlink_lwip_unlock(void);

/* Back-off between reconnect attempts: doubles from MIN to MAX. */
#ifndef NETLINK_RETRY_MIN_MS
#define NETLINK_RETRY_MIN_MS 1000
#endif
#ifndef NETLINK_RETRY_MAX_MS
#define NETLINK_RETRY_MAX_MS 30000
#endif

#endif /* FANPICO_NETLINK_H */
