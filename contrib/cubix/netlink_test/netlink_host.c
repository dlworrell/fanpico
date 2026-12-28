/* netlink_host.c - host test of src/netlink_ppp.c (CUBIX K80, C18)

   SPDX-License-Identifier: GPL-3.0-or-later

   The parent process runs the real netlink_ppp.c as the PPP client, with a
   small TCP echo service on port 7. A forked child runs a second,
   independent lwIP instance as the PPP server: a stand-in for the Wi-Fi
   module's bridge firmware. A socketpair plays the serial wire. The child
   connects to the client's port 7 over the PPP link and checks the echo.

   Steps: start with no module (junk piles up on the wire), module 1 comes
   up and echoes, module 1 dies (link loss must be detected), module 2
   arrives with a different address (client must reconnect and echo again).

   Built and run by build.sh.
*/

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "lwip/init.h"
#include "lwip/tcp.h"
#include "lwip/timeouts.h"
#include "netif/ppp/pppos.h"

#include "netlink.h"
#include "netlink_port.h"

static int wire_fd = -1;      /* parent's end */
static int module_fd = -1;    /* the module's end, inherited by each child */
static int failures = 0;

/* ---- time and port, shared by both roles ---- */
u32_t sys_now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (u32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

u32_t sys_jiffies(void) { return sys_now(); }

/* single-threaded test: the lwIP lock is a no-op */
void netlink_lwip_lock(void) {}
void netlink_lwip_unlock(void) {}

void netlink_port_init(void) {}
int netlink_port_read(uint8_t *buf, int len)
{
	ssize_t n = read(wire_fd, buf, len);
	return n > 0 ? (int)n : 0;
}
void netlink_port_write(const uint8_t *buf, int len)
{
	ssize_t r = write(wire_fd, buf, len);   /* dropped if nobody listens */
	(void)r;
}
uint32_t netlink_port_overruns(void) { return 0; }

static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	fflush(stdout);
	if (!ok)
		failures++;
}

/* ---- child: the stand-in Wi-Fi module (PPP server) ---- */
static const char probe_msg[] = "CUBIX-NETLINK-ECHO-TEST";
static ppp_pcb *srv_ppp;
static struct netif srv_netif;
static int srv_result = -1;
static char srv_rx[64];
static size_t srv_rx_len = 0;
static ip4_addr_t client_addr;

static u32_t srv_out(ppp_pcb *pcb, const void *data, u32_t len, void *ctx)
{
	(void)pcb; (void)ctx;
	ssize_t r = write(module_fd, data, len);
	(void)r;
	return len;
}

static err_t srv_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
	(void)arg; (void)err;
	if (!p)
		return ERR_OK;
	size_t n = pbuf_copy_partial(p, srv_rx + srv_rx_len,
				     sizeof(srv_rx) - 1 - srv_rx_len, 0);
	srv_rx_len += n;
	tcp_recved(tpcb, p->tot_len);
	pbuf_free(p);
	if (srv_rx_len >= strlen(probe_msg))
		srv_result = (memcmp(srv_rx, probe_msg, strlen(probe_msg)) == 0) ? 0 : 2;
	return ERR_OK;
}

static err_t srv_connected(void *arg, struct tcp_pcb *tpcb, err_t err)
{
	(void)arg;
	if (err != ERR_OK)
		return err;
	tcp_recv(tpcb, srv_recv);
	tcp_write(tpcb, probe_msg, strlen(probe_msg), TCP_WRITE_FLAG_COPY);
	tcp_output(tpcb);
	return ERR_OK;
}

static void srv_status(ppp_pcb *pcb, int err, void *ctx)
{
	(void)pcb; (void)ctx;
	if (err == PPPERR_NONE) {
		struct tcp_pcb *t = tcp_new();
		ip_addr_t dst;
		ip_addr_copy_from_ip4(dst, client_addr);
		tcp_connect(t, &dst, 7, srv_connected);
	}
}

static int module_main(const char *client_ip, int seconds)
{
	ip4_addr_t ours;

	lwip_init();
	ip4addr_aton("10.42.0.1", &ours);
	ip4addr_aton(client_ip, &client_addr);
	srv_ppp = pppos_create(&srv_netif, srv_out, srv_status, NULL);
	ppp_set_ipcp_ouraddr(srv_ppp, &ours);
	ppp_set_ipcp_hisaddr(srv_ppp, &client_addr);
	ppp_listen(srv_ppp);

	u32_t until = sys_now() + (u32_t)seconds * 1000;
	uint8_t buf[256];
	while (srv_result < 0 && (int32_t)(sys_now() - until) < 0) {
		ssize_t n = read(module_fd, buf, sizeof(buf));
		if (n > 0)
			pppos_input(srv_ppp, buf, (int)n);
		sys_check_timeouts();
		usleep(1000);
	}
	return srv_result < 0 ? 1 : srv_result;   /* 0 = echo verified */
}

/* Modules must start from a clean, never-initialised lwIP, so they are
   forked by a launcher process that is itself forked before the parent
   touches lwIP. The parent asks for a module with one byte on ctl_w
   ('2' or '3', the last octet of the address to assign); the launcher
   writes back the module's exit code (0 = echo verified) on res_r. */
static int ctl_w = -1, res_r = -1;

static void launcher(int ctl_r, int res_w)
{
	char c;
	while (read(ctl_r, &c, 1) == 1) {
		char ip[16];
		int st = 0;
		snprintf(ip, sizeof(ip), "10.42.0.%c", c);
		pid_t pid = fork();
		if (pid == 0)
			_exit(module_main(ip, 40));
		waitpid(pid, &st, 0);
		char r = WIFEXITED(st) ? (char)WEXITSTATUS(st) : 99;
		if (write(res_w, &r, 1) != 1)
			break;
	}
	_exit(0);
}

static void start_module(char last_octet)
{
	if (write(ctl_w, &last_octet, 1) != 1)
		failures++;
}

/* Module result, or -1 if it has not finished yet. */
static int module_result(void)
{
	char r;
	return read(res_r, &r, 1) == 1 ? r : -1;
}

/* ---- parent: the RP2350 side, echo service on port 7 ---- */
static err_t echo_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
	(void)arg; (void)err;
	if (!p) {
		tcp_close(tpcb);
		return ERR_OK;
	}
	for (struct pbuf *q = p; q; q = q->next)
		tcp_write(tpcb, q->payload, q->len, TCP_WRITE_FLAG_COPY);
	tcp_output(tpcb);
	tcp_recved(tpcb, p->tot_len);
	pbuf_free(p);
	return ERR_OK;
}

static err_t echo_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
	(void)arg;
	if (err != ERR_OK || !newpcb)
		return ERR_VAL;
	tcp_recv(newpcb, echo_recv);
	return ERR_OK;
}

static void echo_listen(void)
{
	struct tcp_pcb *l = tcp_new();
	tcp_bind(l, IP_ANY_TYPE, 7);
	l = tcp_listen(l);
	tcp_accept(l, echo_accept);
}

/* Poll the client until cond() holds or the time runs out; returns 1 if
   cond() held. With want_module set, cond is "the module finished" and its
   result is stored there. */
static int poll_until(int (*cond)(void), int seconds, int *want_module)
{
	u32_t until = sys_now() + (u32_t)seconds * 1000;
	while ((int32_t)(sys_now() - until) < 0) {
		netlink_poll();
		if (want_module) {
			int r = module_result();
			if (r >= 0) {
				*want_module = r;
				return 1;
			}
		}
		if (cond && cond())
			return 1;
		usleep(1000);
	}
	return 0;
}

static struct netlink_status cur(void) { struct netlink_status s; netlink_get_status(&s); return s; }
static int is_up(void) { return cur().state == NETLINK_UP; }
static int is_not_up(void) { return cur().state != NETLINK_UP; }

int main(void)
{
	int sv[2], ctl[2], res[2], st;
	ip4_addr_t want;

	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGPIPE, SIG_IGN);
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0 || pipe(ctl) != 0 || pipe(res) != 0)
		return 2;
	wire_fd = sv[0];
	module_fd = sv[1];      /* parent keeps this open so the wire never "breaks" */
	fcntl(wire_fd, F_SETFL, O_NONBLOCK);
	fcntl(module_fd, F_SETFL, O_NONBLOCK);

	pid_t lp = fork();      /* before any lwIP state exists */
	if (lp == 0) {
		close(wire_fd);
		close(ctl[1]);
		close(res[0]);
		launcher(ctl[0], res[1]);
	}
	close(ctl[0]);
	close(res[1]);
	ctl_w = ctl[1];
	res_r = res[0];
	fcntl(res_r, F_SETFL, O_NONBLOCK);

	netlink_init();
	echo_listen();

	/* 1. no module yet: the client keeps dialling, nothing crashes */
	poll_until(NULL, 3, NULL);
	check("no module: client not up, still trying",
	      cur().state != NETLINK_UP && cur().state != NETLINK_OFF);

	/* 2. module 1 arrives (with 3 s of the client's dialling queued as junk) */
	start_module('2');
	check("module 1: link comes up", poll_until(is_up, 30, NULL));
	ip4addr_aton("10.42.0.2", &want);
	check("module 1: address 10.42.0.2 assigned by the module",
	      cur().local_ip == ip4_addr_get_u32(&want));
	st = -1;
	poll_until(NULL, 45, &st);
	check("module 1: TCP echo across the PPP link verified", st == 0);

	/* 3. module 1 is gone: LCP echoes go unanswered, link must drop */
	check("module 1 gone: link loss detected", poll_until(is_not_up, 15, NULL));
	check("drop counted", cur().drops >= 1);

	/* 4. module 2 with a new address: client reconnects by itself */
	start_module('3');
	check("module 2: link comes up again", poll_until(is_up, 45, NULL));
	ip4addr_aton("10.42.0.3", &want);
	check("module 2: new address 10.42.0.3", cur().local_ip == ip4_addr_get_u32(&want));
	check("retry back-off reset once the link is up", cur().retry_ms == NETLINK_RETRY_MIN_MS);
	st = -1;
	poll_until(NULL, 45, &st);
	check("module 2: TCP echo verified again", st == 0);
	check("link came up twice", cur().ups == 2);

	close(ctl_w);           /* launcher exits */
	waitpid(lp, NULL, 0);
	printf("%s (%d failure%s)\n", failures ? "FAILED" : "all passed",
	       failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
