/* rp_sim.c - the RP2350 controller in the C21 NAT test
   SPDX-License-Identifier: GPL-3.0-or-later

   The firmware's real PPP client (src/netlink_ppp.c, C18) on upstream lwIP,
   with listeners standing in for HTTPS (443), SSH (22) and an unforwarded
   service (80). Each records how many connections it accepted and the last
   client address.
   Usage: rp_sim <uart fd> <control fd> */
#include "sim_common.h"
#include "lwip/dns.h"
#include "netlink.h"
#include "netlink_port.h"

static int uart_fd;

void netlink_lwip_lock(void) {}
void netlink_lwip_unlock(void) {}
void netlink_port_init(void) {}
int netlink_port_read(uint8_t *b, int n) { ssize_t r = read(uart_fd, b, n); return r > 0 ? (int)r : 0; }
void netlink_port_write(const uint8_t *b, int n)
{
	int off = 0;
	while (off < n) {
		ssize_t r = write(uart_fd, b + off, n - off);
		if (r > 0) off += r;
		else if (r < 0 && errno == EAGAIN) usleep(100);
		else return;
	}
}
uint32_t netlink_port_overruns(void) { return 0; }

static struct listener https, ssh, other;

static struct listener *by_port(int port)
{
	return port == 443 ? &https : port == 22 ? &ssh : port == 80 ? &other : NULL;
}

int main(int argc, char **argv)
{
	char line[300];
	struct netlink_status st;

	if (argc < 3) return 2;
	uart_fd = atoi(argv[1]); ctl_fd = atoi(argv[2]);
	sim_nonblock(uart_fd); sim_nonblock(ctl_fd);
	setvbuf(stdout, NULL, _IONBF, 0);

	netlink_init();
	listen_on(&https, 443);
	listen_on(&ssh, 22);
	listen_on(&other, 80);
	{
		struct udp_pcb *u = udp_new();
		udp_bind(u, IP_ANY_TYPE, 7);
		udp_recv(u, udp_echo, NULL);
	}

	for (;;) {
		netlink_poll();
		probe_poll();
		if (ctl_poll(line, sizeof(line))) {
			char ip[40]; int port;
			if (!strcmp(line, "up")) {
				netlink_get_status(&st);
				reply("%s %s", st.state == NETLINK_UP ? "up" : "down",
				      ip4addr_ntoa(netif_ip4_addr(netif_default ? netif_default : netif_list)));
			} else if (!strcmp(line, "dns")) {
				reply("%s", ipaddr_ntoa(dns_getserver(0)));
			} else if (!strcmp(line, "peer udp")) {
				reply("%s", ipaddr_ntoa(&udp_last_peer));
			} else if (sscanf(line, "peer %d", &port) == 1 && by_port(port)) {
				struct listener *l = by_port(port);
				reply("%u %s", (unsigned)l->accepts, l->accepts ? ipaddr_ntoa(&l->last_peer) : "-");
			} else if (sscanf(line, "tcp %39s %d", ip, &port) == 2) {
				probe_tcp(ip, port);
			} else if (sscanf(line, "udp %39s %d", ip, &port) == 2) {
				probe_udp(ip, port);
			} else reply("unknown");
		}
		usleep(200);
	}
}
