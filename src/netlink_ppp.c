/* netlink_ppp.c
   CUBIX K80 (C18): PPP-over-UART client that gives lwIP an IP link
   through an external Wi-Fi module.

   SPDX-License-Identifier: GPL-3.0-or-later

   Platform-independent: everything below the byte stream is in
   netlink_port.h, so the same file runs in the host test against a
   second lwIP instance acting as the PPP server.

   Behaviour:
   - netlink_init() starts lwIP and dials. netlink_poll() must be called
     often from one loop (core0 on the RP2350); it feeds received bytes to
     lwIP and runs the lwIP timers.
   - Link loss is found by LCP echo (every NETLINK_LCP_ECHO_S seconds,
     dead after LCP_MAXECHOFAILS misses), or when the module stops
     answering negotiation.
   - After any failure the client waits, then dials again. The wait
     doubles from NETLINK_RETRY_MIN_MS up to NETLINK_RETRY_MAX_MS and
     resets once the link comes up.
   - No PPP authentication: the link is a wire inside the enclosure. All
     remote access is protected end to end by TLS and SSH on the RP2350.
*/

#include <string.h>

#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/netif.h"
#include "netif/ppp/pppos.h"

#include "netlink.h"
#include "netlink_port.h"

#ifdef NETLINK_HOST_TEST
#include <stdio.h>
#define NL_LOG(...) do { printf("    netlink: " __VA_ARGS__); printf("\n"); } while (0)
#else
#include "fanpico.h"
#define NL_LOG(...) log_msg(LOG_NOTICE, "netlink: " __VA_ARGS__)
#endif

#if PPP_SUPPORT && PPPOS_SUPPORT

static struct netif ppp_netif;
static ppp_pcb *ppp = NULL;
static struct netlink_status status;
static uint32_t retry_at_ms;

static const char *state_names[] = { "OFF", "CONNECTING", "UP", "WAIT" };

const char *netlink_state_str(enum netlink_state s)
{
	return ((unsigned)s < sizeof(state_names) / sizeof(state_names[0]) ?
		state_names[s] : "?");
}

static u32_t output_cb(ppp_pcb *pcb, const void *data, u32_t len, void *ctx)
{
	(void)pcb;
	(void)ctx;
	netlink_port_write((const uint8_t *)data, (int)len);
	return len;
}

static void status_cb(ppp_pcb *pcb, int err, void *ctx)
{
	(void)ctx;

	if (err == PPPERR_NONE) {
		struct netif *nif = ppp_netif(pcb);
		status.state = NETLINK_UP;
		status.local_ip = ip4_addr_get_u32(netif_ip4_addr(nif));
		status.peer_ip = ip4_addr_get_u32(netif_ip4_gw(nif));
		status.ups++;
		status.retry_ms = NETLINK_RETRY_MIN_MS;
		NL_LOG("link up, address %s", ip4addr_ntoa(netif_ip4_addr(nif)));
		return;
	}

	/* Any error ends this attempt; lwIP has returned the PCB to the
	 * dead phase, so it can be dialled again after the back-off. */
	if (status.state == NETLINK_UP || status.state == NETLINK_CONNECTING)
		status.drops++;
	status.last_error = err;
	status.local_ip = 0;
	status.peer_ip = 0;
	status.state = NETLINK_WAIT;
	retry_at_ms = sys_now() + status.retry_ms;
	NL_LOG("link down (PPP error %d), retry in %lu ms", err,
	       (unsigned long)status.retry_ms);
	status.retry_ms *= 2;
	if (status.retry_ms > NETLINK_RETRY_MAX_MS)
		status.retry_ms = NETLINK_RETRY_MAX_MS;
}

static void dial(void)
{
	err_t r = ppp_connect(ppp, 0);

	if (r == ERR_OK) {
		status.state = NETLINK_CONNECTING;
	} else {
		status.state = NETLINK_WAIT;
		retry_at_ms = sys_now() + status.retry_ms;
	}
}

void netlink_init(void)
{
	memset(&status, 0, sizeof(status));
	status.retry_ms = NETLINK_RETRY_MIN_MS;

	netlink_port_init();
	netlink_lwip_lock();
	lwip_init();

	ppp = pppos_create(&ppp_netif, output_cb, status_cb, NULL);
	if (!ppp) {
		netlink_lwip_unlock();
		NL_LOG("pppos_create failed");
		return;
	}
#if PPP_AUTH_SUPPORT
	ppp_set_auth(ppp, PPPAUTHTYPE_NONE, NULL, NULL);
#endif
	ppp_set_default(ppp);
	ppp_set_usepeerdns(ppp, 1);
	dial();
	netlink_lwip_unlock();
}

void netlink_poll(void)
{
	uint8_t buf[256];
	int n;

	if (!ppp)
		return;

	netlink_lwip_lock();
	while ((n = netlink_port_read(buf, sizeof(buf))) > 0)
		pppos_input(ppp, buf, n);

	sys_check_timeouts();

	if (status.state == NETLINK_WAIT && (int32_t)(sys_now() - retry_at_ms) >= 0)
		dial();
	netlink_lwip_unlock();
}

void netlink_get_status(struct netlink_status *st)
{
	*st = status;
}

#endif /* PPP_SUPPORT && PPPOS_SUPPORT */
