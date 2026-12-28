/* module_net.h - CUBIX K80 Wi-Fi module: PPP server, NAT, forwards (C21)

   SPDX-License-Identifier: GPL-3.0-or-later

   Uses only lwIP's raw API plus esp-lwip's NAPT, so the same file runs in
   the ESP-IDF firmware and in the host test. All functions except the
   input hook must be called with the lwIP core locked (in the tcpip
   thread on ESP-IDF).
*/
#ifndef MODULE_NET_H
#define MODULE_NET_H

#include <stdint.h>
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "netif/ppp/ppp.h"
#include "module_core.h"

/* writes PPP bytes to the UART towards the RP2350 */
typedef void (*mnet_uart_write_fn)(const uint8_t *data, size_t len);

struct mnet_stats {
	uint32_t ppp_ups, ppp_downs;
	uint32_t allowed, dropped;   /* SYN-or-any TCP to forwarded ports */
	uint32_t fwd_applied;        /* times the port forwards were (re)applied */
};

/* Start the PPP server towards the RP2350 (10.42.0.1 <-> 10.42.0.2). cfg
 * stays owned by the caller and is read live by the input hook, so an
 * allow-list change takes effect at once. */
int mnet_start(const struct core_cfg *cfg, mnet_uart_write_fn uart_write);

/* Bytes from the UART (call with the core locked, or use pppos_input_tcpip
 * on mnet_ppp() from another thread). */
void mnet_uart_input(const uint8_t *data, size_t len);

/* The Wi-Fi side got (or lost: 0) its address; dns is passed to the RP2350
 * at the next PPP negotiation. Addresses in network byte order, as in
 * ip4_addr_t.addr. */
void mnet_wan_changed(uint32_t wan_addr, uint32_t dns_addr);

/* Re-apply the forwards (after a configuration change). */
void mnet_apply_forwards(void);

/* The LWIP_HOOK_IP4_INPUT hook: drops TCP to a forwarded port from a
 * source not on the allow-list. Returns 1 if it ate (freed) the packet. */
int mnet_ip4_input_hook(struct pbuf *p, struct netif *inp);

ppp_pcb *mnet_ppp(void);
int mnet_ppp_up(void);
void mnet_get_stats(struct mnet_stats *s);

#endif
