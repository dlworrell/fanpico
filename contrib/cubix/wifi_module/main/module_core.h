/* module_core.h - CUBIX K80 Wi-Fi module: policy and configuration (C21)

   SPDX-License-Identifier: GPL-3.0-or-later

   Portable C, no ESP-IDF or lwIP: the allow-list, the port forwards, the
   saved configuration and the console commands. Tested on the host.
   Addresses are IPv4 in host byte order.
*/
#ifndef MODULE_CORE_H
#define MODULE_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CORE_SSID_MAX      32
#define CORE_PASS_MAX      64
#define CORE_ALLOW_MAX     16
#define CORE_FWD_MAX       4
#define CORE_LINE_MAX      256

/* The link to the RP2350 (C18): fixed addresses, assigned by the module */
#define CORE_PPP_MODULE_IP  0x0A2A0001u   /* 10.42.0.1 */
#define CORE_PPP_RP2350_IP  0x0A2A0002u   /* 10.42.0.2 */

struct core_cidr {
	uint32_t addr;     /* network address */
	uint8_t  prefix;   /* 0..32 */
};

struct core_fwd {
	uint16_t ext_port; /* port on the module's Wi-Fi address */
	uint16_t int_port; /* port on the RP2350 */
};

struct core_cfg {
	uint32_t version;
	char ssid[CORE_SSID_MAX + 1];
	char pass[CORE_PASS_MAX + 1];
	uint8_t n_allow;
	struct core_cidr allow[CORE_ALLOW_MAX];
	uint8_t n_fwd;
	struct core_fwd fwd[CORE_FWD_MAX];
};

#define CORE_CFG_VERSION 1

/* Defaults: no Wi-Fi credentials, an EMPTY allow-list (nothing gets in),
 * forwards for HTTPS (443) and SSH (22) only. */
void core_defaults(struct core_cfg *c);

/* Parse "a.b.c.d" or "a.b.c.d/n". Returns 0 on success. Host bits in the
 * address are rejected ("10.0.0.5/24" is a mistake, not a network). */
int core_parse_cidr(const char *s, struct core_cidr *out);

/* Parse a comma-separated allow-list; replaces c->allow on success only. */
int core_set_allow(struct core_cfg *c, const char *list);

/* Parse "ext:int,ext:int" (TCP). Only the RP2350's HTTPS and SSH services
 * may be forwarded: int must be 443 or 22 (C19 policy). Replaces c->fwd on
 * success only. */
int core_set_forwards(struct core_cfg *c, const char *list);

/* Is this source address on the allow-list? */
bool core_allowed(const struct core_cfg *c, uint32_t src);

/* The packet-filter decision for a packet arriving on Wi-Fi: returns true
 * to drop it.
 * - Anything addressed into the link's subnet (10.42.0.0/24) is dropped:
 *   with IP forwarding on (NAT needs it), a LAN host could otherwise route
 *   straight to the RP2350 on any port, around the forwards and the
 *   allow-list. Legitimate replies arrive for the module's Wi-Fi address.
 * - TCP to a forwarded port is dropped unless the source is allow-listed.
 * - Anything else (replies to the RP2350's outbound NAT flows) is left to
 *   the NAT. */
bool core_drop_inbound(const struct core_cfg *c, uint8_t ip_proto, uint16_t dst_port,
		       uint32_t src, uint32_t dst);

/* is this address inside the module <-> RP2350 link subnet? */
bool core_in_link_subnet(uint32_t a);

/* Check a loaded configuration (from flash); 0 if usable. */
int core_validate(const struct core_cfg *c);

/* Console. Executes one line; writes the reply into out. Returns:
 *   0  done, nothing else to do
 *   1  configuration changed in RAM (not saved yet)
 *   2  "save": the caller writes the configuration to flash
 *   3  "reboot": the caller restarts
 *  -1  error (the reply says why)
 * Commands:
 *   show                      configuration (the Wi-Fi password is hidden)
 *   wifi <ssid> [password]    station credentials (no spaces in either)
 *   allow <cidr>[,<cidr>...]  allow-list for the forwarded ports
 *   allow none                empty allow-list (nothing gets in)
 *   forward <ext>:<int>[,...] TCP forwards to the RP2350 (int 443 or 22)
 *   save / reboot / help
 */
int core_console(struct core_cfg *c, const char *line, char *out, size_t outlen);

void core_format_ip(uint32_t a, char *out, size_t len);

#endif
