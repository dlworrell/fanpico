/* sim_common.h - shared helpers for the C21 NAT test programs
   SPDX-License-Identifier: GPL-3.0-or-later

   Included once by each simulator, after its lwIP headers:
   - a point-to-point raw-IP netif over a SOCK_SEQPACKET socket (one IP
     packet per message), standing in for Wi-Fi;
   - a line-based control channel to the test driver;
   - TCP/UDP probe helpers. */
#ifndef SIM_COMMON_H
#define SIM_COMMON_H

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "lwip/timeouts.h"

u32_t sys_now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (u32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}
u32_t sys_jiffies(void) { return sys_now(); }

static void sim_nonblock(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK); }

/* ---- raw-IP link ---- */
static int raw_fd = -1;

static err_t raw_output(struct netif *n, struct pbuf *p, const ip4_addr_t *ip)
{
	static u8_t buf[2048];
	u16_t len = pbuf_copy_partial(p, buf, sizeof(buf), 0);
	(void)n; (void)ip;
	if (send(raw_fd, buf, len, MSG_DONTWAIT) < 0) { /* full: drop, as a radio would */ }
	return ERR_OK;
}

static err_t raw_netif_init(struct netif *n)
{
	n->name[0] = 'w'; n->name[1] = 'l';
	n->output = raw_output;
	n->mtu = 1500;
	n->flags = NETIF_FLAG_LINK_UP;
	return ERR_OK;
}

static void raw_poll(struct netif *n)
{
	static u8_t buf[2048];
	ssize_t len;
	while ((len = recv(raw_fd, buf, sizeof(buf), MSG_DONTWAIT)) > 0) {
		struct pbuf *p = pbuf_alloc(PBUF_RAW, (u16_t)len, PBUF_POOL);
		if (!p) return;
		pbuf_take(p, buf, (u16_t)len);
		if (n->input(p, n) != ERR_OK) pbuf_free(p);
	}
}

/* ---- control channel ---- */
static int ctl_fd = -1;
static char ctl_buf[512];
static size_t ctl_len;

static void reply(const char *fmt, ...)
{
	char b[512]; va_list ap;
	va_start(ap, fmt); vsnprintf(b, sizeof(b) - 2, fmt, ap); va_end(ap);
	strcat(b, "\n");
	if (write(ctl_fd, b, strlen(b)) < 0) exit(0);
}

/* returns 1 and fills line when a full command line arrived */
static int ctl_poll(char *line, size_t len)
{
	char *nl;
	ssize_t n = read(ctl_fd, ctl_buf + ctl_len, sizeof(ctl_buf) - 1 - ctl_len);
	if (n == 0) exit(0);   /* driver gone */
	if (n > 0) { ctl_len += n; ctl_buf[ctl_len] = 0; }
	if (!(nl = strchr(ctl_buf, '\n'))) return 0;
	*nl = 0;
	strncpy(line, ctl_buf, len - 1);
	line[len - 1] = 0;
	memmove(ctl_buf, nl + 1, strlen(nl + 1) + 1);
	ctl_len = strlen(ctl_buf);
	return 1;
}

/* ---- servers that record who connected ---- */
struct listener { u16_t port; u32_t accepts; ip_addr_t last_peer; };

static err_t echo_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
	(void)arg; (void)err;
	if (!p) { tcp_arg(pcb, NULL); tcp_close(pcb); return ERR_OK; }
	for (struct pbuf *q = p; q; q = q->next) tcp_write(pcb, q->payload, q->len, TCP_WRITE_FLAG_COPY);
	tcp_output(pcb);
	tcp_recved(pcb, p->tot_len);
	pbuf_free(p);
	return ERR_OK;
}

static err_t echo_accept(void *arg, struct tcp_pcb *pcb, err_t err)
{
	struct listener *l = arg;
	if (err != ERR_OK || !pcb) return ERR_VAL;
	l->accepts++;
	ip_addr_copy(l->last_peer, pcb->remote_ip);
	tcp_recv(pcb, echo_recv);
	return ERR_OK;
}

static void listen_on(struct listener *l, u16_t port)
{
	struct tcp_pcb *pcb = tcp_new();
	l->port = port;
	tcp_bind(pcb, IP_ANY_TYPE, port);
	pcb = tcp_listen(pcb);
	tcp_arg(pcb, l);
	tcp_accept(pcb, echo_accept);
}

/* UDP echo that records the sender */
static ip_addr_t udp_last_peer;
static void udp_echo(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
	(void)arg;
	ip_addr_copy(udp_last_peer, *addr);
	udp_sendto(pcb, p, addr, port);
	pbuf_free(p);
}

/* ---- client probes: result is reported when known ---- */
static struct { int active; struct tcp_pcb *pcb; u32_t deadline; int udp; struct udp_pcb *upcb; } probe;

static void probe_done(const char *result)
{
	if (probe.pcb) {
		tcp_arg(probe.pcb, NULL); tcp_err(probe.pcb, NULL); tcp_recv(probe.pcb, NULL);
		tcp_abort(probe.pcb);
		probe.pcb = NULL;
	}
	if (probe.upcb) { udp_remove(probe.upcb); probe.upcb = NULL; }
	probe.active = 0;
	reply("%s", result);
}

static err_t probe_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
	(void)arg; (void)err;
	if (!p) { probe_done("tcp closed"); return ERR_ABRT; }
	tcp_recved(pcb, p->tot_len);
	pbuf_free(p);
	probe_done("tcp ok");
	return ERR_ABRT;
}

static void probe_err(void *arg, err_t err)
{
	(void)arg;
	probe.pcb = NULL;
	probe_done(err == ERR_RST ? "tcp refused" : "tcp error");
}

static err_t probe_connected(void *arg, struct tcp_pcb *pcb, err_t err)
{
	(void)arg; (void)err;
	tcp_write(pcb, "hello\n", 6, TCP_WRITE_FLAG_COPY);
	tcp_output(pcb);
	return ERR_OK;
}

static void probe_tcp(const char *ip, int port)
{
	ip_addr_t a;
	ipaddr_aton(ip, &a);
	probe.pcb = tcp_new();
	probe.active = 1; probe.deadline = sys_now() + 4000;
	tcp_err(probe.pcb, probe_err);
	tcp_recv(probe.pcb, probe_recv);
	if (tcp_connect(probe.pcb, &a, (u16_t)port, probe_connected) != ERR_OK)
		probe_done("tcp error");
}

static void probe_udp_recv(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
	(void)arg; (void)pcb; (void)addr; (void)port;
	pbuf_free(p);
	probe_done("udp ok");
}

static void probe_udp(const char *ip, int port)
{
	ip_addr_t a;
	struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, 5, PBUF_RAM);
	ipaddr_aton(ip, &a);
	pbuf_take(p, "ping\n", 5);
	probe.upcb = udp_new();
	probe.active = 1; probe.deadline = sys_now() + 4000;
	udp_recv(probe.upcb, probe_udp_recv, NULL);
	udp_sendto(probe.upcb, p, &a, (u16_t)port);
	pbuf_free(p);
}

static void probe_poll(void)
{
	if (probe.active && (int32_t)(sys_now() - probe.deadline) > 0)
		probe_done(probe.upcb ? "udp timeout" : "tcp timeout");
}

#endif
