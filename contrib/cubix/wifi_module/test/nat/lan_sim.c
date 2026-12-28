/* lan_sim.c - a host on the Wi-Fi network in the C21 NAT test
   SPDX-License-Identifier: GPL-3.0-or-later

   Upstream lwIP on the raw-IP link to the module. Its address can be
   changed to play an allowed or a refused client. Runs TCP and UDP echo
   services on port 7 that record who reached them.
   Usage: lan_sim <wifi fd> <control fd> */
#include "sim_common.h"

static struct listener echo7;

int main(int argc, char **argv)
{
	struct netif n;
	ip4_addr_t ip, mask, gw;
	char line[300];
	struct udp_pcb *u;

	if (argc < 3) return 2;
	raw_fd = atoi(argv[1]); ctl_fd = atoi(argv[2]);
	sim_nonblock(raw_fd); sim_nonblock(ctl_fd);
	setvbuf(stdout, NULL, _IONBF, 0);

	lwip_init();
	IP4_ADDR(&ip, 192, 168, 50, 10); IP4_ADDR(&mask, 255, 255, 255, 0); IP4_ADDR(&gw, 192, 168, 50, 1);
	netif_add(&n, &ip, &mask, &gw, NULL, raw_netif_init, ip4_input);
	netif_set_default(&n);   /* everything goes to the module, as a gateway */
	netif_set_up(&n);
	listen_on(&echo7, 7);
	u = udp_new();
	udp_bind(u, IP_ANY_TYPE, 7);
	udp_recv(u, udp_echo, NULL);

	for (;;) {
		raw_poll(&n);
		probe_poll();
		if (ctl_poll(line, sizeof(line))) {
			char a[40]; int port;
			if (sscanf(line, "setip %39s", a) == 1) {
				ip4addr_aton(a, &ip);
				netif_set_ipaddr(&n, &ip);
				reply("ok");
			} else if (sscanf(line, "tcp %39s %d", a, &port) == 2) {
				probe_tcp(a, port);
			} else if (sscanf(line, "udp %39s %d", a, &port) == 2) {
				probe_udp(a, port);
			} else if (!strcmp(line, "peer tcp")) {
				reply("%u %s", (unsigned)echo7.accepts, echo7.accepts ? ipaddr_ntoa(&echo7.last_peer) : "-");
			} else if (!strcmp(line, "peer udp")) {
				reply("%s", ipaddr_ntoa(&udp_last_peer));
			} else reply("unknown");
		}
		sys_check_timeouts();
		usleep(200);
	}
}
