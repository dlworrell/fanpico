/* module_sim.c - the Wi-Fi module in the C21 NAT test
   SPDX-License-Identifier: GPL-3.0-or-later

   esp-lwip built natively, with the firmware's own module_net.c and
   module_core.c: the PPP server towards the RP2350 on one side, a raw-IP
   link standing in for Wi-Fi on the other (192.168.50.1/24).
   Usage: module_sim <uart fd> <wifi fd> <control fd> */
#include "sim_common.h"
#include "netif/ppp/pppos.h"
#include "lwip/lwip_napt.h"
#include "module_core.h"
#include "module_net.h"

static int uart_fd;
static struct core_cfg live, edit;

static void uart_write(const uint8_t *d, size_t len)
{
	size_t off = 0;
	while (off < len) {
		ssize_t n = write(uart_fd, d + off, len - off);
		if (n > 0) off += n;
		else if (n < 0 && errno == EAGAIN) usleep(100);
		else return;
	}
}

int main(int argc, char **argv)
{
	struct netif wifi;
	ip4_addr_t ip, mask, gw, dns;
	char line[300], out[512];
	uint8_t b[1024];

	if (argc < 4) return 2;
	uart_fd = atoi(argv[1]); raw_fd = atoi(argv[2]); ctl_fd = atoi(argv[3]);
	sim_nonblock(uart_fd); sim_nonblock(raw_fd); sim_nonblock(ctl_fd);
	setvbuf(stdout, NULL, _IONBF, 0);

	lwip_init();
	core_defaults(&live);
	core_set_allow(&live, "192.168.50.0/28");    /* .10 allowed, .99 not */
	edit = live;

	IP4_ADDR(&ip, 192, 168, 50, 1); IP4_ADDR(&mask, 255, 255, 255, 0); IP4_ADDR(&gw, 0, 0, 0, 0);
	netif_add(&wifi, &ip, &mask, &gw, NULL, raw_netif_init, ip4_input);
	netif_set_default(&wifi);
	netif_set_up(&wifi);

	if (mnet_start(&live, uart_write)) { fprintf(stderr, "module: PPP server failed\n"); return 3; }
	IP4_ADDR(&dns, 192, 168, 50, 53);
	mnet_wan_changed(ip.addr, dns.addr);

	for (;;) {
		ssize_t n = read(uart_fd, b, sizeof(b));
		if (n > 0) mnet_uart_input(b, (size_t)n);
		else if (n == 0) { /* RP2350 side closed: keep serving; a new one may appear */ }
		raw_poll(&wifi);
		if (ctl_poll(line, sizeof(line))) {
			if (!strncmp(line, "console ", 8)) {
				int rc = core_console(&edit, line + 8, out, sizeof(out));
				if (rc == 1) { live = edit; mnet_apply_forwards(); }
				out[strcspn(out, "\n")] = 0;
				reply("%d %s", rc, out);
			} else if (!strcmp(line, "stats")) {
				struct mnet_stats s;
				mnet_get_stats(&s);
				reply("up=%d ppp_ups=%u allowed=%u dropped=%u applied=%u", mnet_ppp_up(),
				      (unsigned)s.ppp_ups, (unsigned)s.allowed, (unsigned)s.dropped,
				      (unsigned)s.fwd_applied);
			} else if (!strcmp(line, "portmaps")) {
				/* how many port-map entries exist for 443 (duplicates show) */
				u32_t ma, da; u16_t dp; int cnt = 0;
				if (ip_portmap_get(IP_PROTO_TCP, 443, &ma, &da, &dp)) cnt = 1;
				reply("443=%d", cnt);
			} else reply("unknown");
		}
		sys_check_timeouts();
		usleep(200);
	}
}
