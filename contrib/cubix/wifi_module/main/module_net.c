/* module_net.c - CUBIX K80 Wi-Fi module: PPP server, NAT, forwards (C21)

   SPDX-License-Identifier: GPL-3.0-or-later

   Traffic rules (C18, C19):
   - The RP2350 is 10.42.0.2 on a PPP link; the module is 10.42.0.1. No PPP
     authentication: the UART wires are the trust boundary.
   - Outbound from the RP2350 (DNS, SNTP, MQTT, step-ca) is NAT'd to the
     module's Wi-Fi address (esp-lwip NAPT enabled on the PPP interface).
   - Inbound: only the configured TCP forwards (HTTPS 443 and SSH 22 by
     default), only from allow-listed sources. Forwarding rewrites only the
     destination, so the RP2350 sees the client's real address and can
     apply its own SSH allow-list.
   - The module holds no TLS or SSH keys and terminates no connections
     for the RP2350; it only routes.
*/
#include <string.h>

#include "lwip/opt.h"
#include "lwip/ip4.h"
#include "lwip/prot/ip.h"
#include "lwip/prot/ip4.h"
#include "lwip/prot/tcp.h"
#include "lwip/lwip_napt.h"
#include "netif/ppp/pppos.h"

#include "module_net.h"

static struct {
	const struct core_cfg *cfg;
	mnet_uart_write_fn uart_write;
	ppp_pcb *ppp;
	struct netif ppp_netif;
	int up;
	uint32_t wan_addr;          /* network byte order, 0 = none */
	uint32_t dns_addr;
	uint16_t mapped[CORE_FWD_MAX];
	int n_mapped;
	struct mnet_stats st;
} M;

static u32_t ppp_out(ppp_pcb *pcb, const void *data, u32_t len, void *ctx)
{
	(void)pcb;
	(void)ctx;
	M.uart_write(data, len);
	return len;
}

static void remove_forwards(void)
{
	for (int i = 0; i < M.n_mapped; i++) {
		/* esp-lwip's ip_portmap_add can leave duplicates: remove them all */
		while (ip_portmap_remove(IP_PROTO_TCP, M.mapped[i]))
			;
	}
	M.n_mapped = 0;
}

void mnet_apply_forwards(void)
{
	ip4_addr_t rp;

	remove_forwards();
	if (!M.up || !M.wan_addr)
		return;   /* reapplied when both the link and the Wi-Fi address exist */
	IP4_ADDR(&rp, (CORE_PPP_RP2350_IP >> 24) & 255, (CORE_PPP_RP2350_IP >> 16) & 255,
		 (CORE_PPP_RP2350_IP >> 8) & 255, CORE_PPP_RP2350_IP & 255);
	for (int i = 0; i < M.cfg->n_fwd; i++) {
		while (ip_portmap_remove(IP_PROTO_TCP, M.cfg->fwd[i].ext_port))
			;
		if (ip_portmap_add(IP_PROTO_TCP, M.wan_addr, M.cfg->fwd[i].ext_port,
				   rp.addr, M.cfg->fwd[i].int_port))
			M.mapped[M.n_mapped++] = M.cfg->fwd[i].ext_port;
	}
	M.st.fwd_applied++;
}

static void set_dns(void)
{
	ip4_addr_t dns;

	if (!M.dns_addr)
		return;
	dns.addr = M.dns_addr;
	ppp_set_ipcp_dnsaddr(M.ppp, 0, &dns);
}

static void ppp_status(ppp_pcb *pcb, int err, void *ctx)
{
	(void)ctx;
	if (err == PPPERR_NONE) {
		M.up = 1;
		M.st.ppp_ups++;
		/* NAT for everything the RP2350 sends out; this also sets up the
		 * port-map table, so forwards are added after it */
		ip_napt_enable_netif(&M.ppp_netif, 1);
		mnet_apply_forwards();
		return;
	}
	if (M.up)
		M.st.ppp_downs++;
	M.up = 0;
	remove_forwards();
	if (err != PPPERR_USER) {
		/* the RP2350 went away: wait for it to dial again */
		set_dns();
		ppp_listen(pcb);
	}
}

int mnet_start(const struct core_cfg *cfg, mnet_uart_write_fn uart_write)
{
	ip4_addr_t ours, his;

	memset(&M, 0, sizeof(M));
	M.cfg = cfg;
	M.uart_write = uart_write;
	M.ppp = pppos_create(&M.ppp_netif, ppp_out, ppp_status, NULL);
	if (!M.ppp)
		return -1;
	IP4_ADDR(&ours, 10, 42, 0, 1);
	IP4_ADDR(&his, 10, 42, 0, 2);
	ppp_set_ipcp_ouraddr(M.ppp, &ours);
	ppp_set_ipcp_hisaddr(M.ppp, &his);
	/* not the default route: that stays on Wi-Fi */
	return ppp_listen(M.ppp) == ERR_OK ? 0 : -1;
}

void mnet_uart_input(const uint8_t *data, size_t len)
{
	if (M.ppp)
		pppos_input(M.ppp, (u8_t *)data, (int)len);
}

void mnet_wan_changed(uint32_t wan_addr, uint32_t dns_addr)
{
	M.wan_addr = wan_addr;
	if (dns_addr)
		M.dns_addr = dns_addr;
	if (M.ppp && !M.up)
		set_dns();
	mnet_apply_forwards();
}

int mnet_ip4_input_hook(struct pbuf *p, struct netif *inp)
{
	const struct ip_hdr *iph;
	const struct tcp_hdr *tcph;
	u16_t hlen, off;

	if (!M.cfg || inp == &M.ppp_netif || p->len < IP_HLEN)
		return 0;
	iph = (const struct ip_hdr *)p->payload;
	if (IPH_V(iph) != 4)
		return 0;
	/* nothing from Wi-Fi may be addressed into the link subnet: with IP
	 * forwarding on, that would reach the RP2350 around the forwards */
	if (core_in_link_subnet(lwip_ntohl(iph->dest.addr))) {
		pbuf_free(p);
		M.st.dropped++;
		return 1;
	}
	if (IPH_PROTO(iph) != IP_PROTO_TCP)
		return 0;
	hlen = IPH_HL_BYTES(iph);
	off = lwip_ntohs(IPH_OFFSET(iph));
	if (hlen < IP_HLEN || (off & IP_OFFMASK))
		return 0;   /* malformed or a later fragment: no TCP header here */
	if (p->len < hlen + 4) {
		/* a first fragment too short to hold the ports: never forwarded */
		pbuf_free(p);
		M.st.dropped++;
		return 1;
	}
	tcph = (const struct tcp_hdr *)((const u8_t *)p->payload + hlen);
	if (core_drop_inbound(M.cfg, IP_PROTO_TCP, lwip_ntohs(tcph->dest),
			      lwip_ntohl(iph->src.addr), lwip_ntohl(iph->dest.addr))) {
		pbuf_free(p);
		M.st.dropped++;
		return 1;
	}
	for (int i = 0; i < M.cfg->n_fwd; i++)
		if (M.cfg->fwd[i].ext_port == lwip_ntohs(tcph->dest)) {
			M.st.allowed++;
			break;
		}
	return 0;
}

ppp_pcb *mnet_ppp(void)
{
	return M.ppp;
}

int mnet_ppp_up(void)
{
	return M.up;
}

void mnet_get_stats(struct mnet_stats *s)
{
	*s = M.st;
}
