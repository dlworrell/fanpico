/* mqtt_tls_test.c - host test of the upstream MQTT broker patch (from C22)

   SPDX-License-Identifier: GPL-3.0-or-later

   Controller side (parent): real netlink_ppp.c, real lwIP MQTT client and
   altcp_tls (mbedTLS) with the netlink build's lwIP and mbedTLS options,
   including ALTCP_MBEDTLS_AUTHMODE. It connects the way src/mqtt.c does on
   the netlink build: CA-only client config, mqtt_client_connect(), then
   mbedtls_ssl_set_hostname() while still holding lwIP.

   Module side (forked child): lwIP PPP server plus a minimal TLS MQTT
   broker on four ports, each with its own certificate:
     8001  broker.test, signed by the trusted CA      -> must connect
     8002  broker.test, signed by another CA          -> must fail
     8003  other.test,  signed by the trusted CA      -> must fail (name)
     8004  broker.test, self-signed                   -> must fail
   The broker answers CONNECT with CONNACK and records, per port, whether
   any MQTT data (and so the password) ever arrived.

   Usage: mqtt_tls_test <dir with ca.pem and srvN.{key,crt}> [nohost]
   "nohost" skips the hostname step (mutation check); "noca" connects
   without a CA, as upstream does when SYS:MQTT:CA is not set.
*/

#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tls.h"
#include "lwip/apps/mqtt.h"
#include "lwip/apps/mqtt_priv.h"
#include "netif/ppp/pppos.h"
#include "mbedtls/ssl.h"
#include "mbedtls/platform_time.h"

#include "netlink.h"
#include "netlink_port.h"

#define PASSWORD "s3cret-broker-password"

static int wire_fd = -1, module_fd = -1;
static const char *dir;
static int failures = 0;

u32_t sys_now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (u32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}
u32_t sys_jiffies(void) { return sys_now(); }
void netlink_lwip_lock(void) {}
void netlink_lwip_unlock(void) {}
void netlink_port_init(void) {}
int netlink_port_read(uint8_t *b, int n) { ssize_t r = read(wire_fd, b, n); return r > 0 ? (int)r : 0; }
void netlink_port_write(const uint8_t *b, int n) { ssize_t r = write(wire_fd, b, n); (void)r; }
uint32_t netlink_port_overruns(void) { return 0; }
int mbedtls_hardware_poll(void *d, unsigned char *out, size_t len, size_t *olen)
{
	FILE *fp = fopen("/dev/urandom", "rb");
	(void)d;
	*olen = fp ? fread(out, 1, len, fp) : 0;
	if (fp) fclose(fp);
	return *olen == len ? 0 : -1;
}
mbedtls_ms_time_t mbedtls_ms_time(void) { return (mbedtls_ms_time_t)sys_now(); }

static char *slurp(const char *name, size_t *len)
{
	char p[512]; FILE *fp; long n; char *b;
	snprintf(p, sizeof(p), "%s/%s", dir, name);
	if (!(fp = fopen(p, "rb"))) { perror(p); exit(3); }
	fseek(fp, 0, SEEK_END); n = ftell(fp); rewind(fp);
	b = calloc(1, n + 1);
	if (fread(b, 1, n, fp) != (size_t)n) exit(3);
	fclose(fp);
	*len = n + 1;   /* PEM parsers want the terminating NUL counted */
	return b;
}

static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	fflush(stdout);
	if (!ok) failures++;
}

/* ---------------- module: PPP server + minimal TLS broker ---------------- */
static ppp_pcb *srv_ppp;
static struct netif srv_netif;
static int got_data[5], got_password[5];

static u32_t srv_out(ppp_pcb *p, const void *d, u32_t l, void *c)
{
	(void)p; (void)c;
	ssize_t r = write(module_fd, d, l); (void)r;
	return l;
}
static void srv_status(ppp_pcb *p, int e, void *c) { (void)p; (void)e; (void)c; }

static void save_stats(void)
{
	char p[512]; FILE *fp;
	snprintf(p, sizeof(p), "%s/broker_stats", dir);
	if ((fp = fopen(p, "w"))) {
		for (int i = 1; i <= 4; i++)
			fprintf(fp, "%d %d %d\n", i, got_data[i], got_password[i]);
		fclose(fp);
	}
}

static err_t broker_recv(void *arg, struct altcp_pcb *pcb, struct pbuf *p, err_t err)
{
	int port = (int)(intptr_t)arg;
	(void)err;
	if (!p) {
		altcp_close(pcb);
		return ERR_OK;
	}
	char buf[512];
	u16_t n = pbuf_copy_partial(p, buf, sizeof(buf) - 1, 0);
	buf[n] = 0;
	got_data[port] = 1;
	if (memmem(buf, n, PASSWORD, strlen(PASSWORD)))
		got_password[port] = 1;
	save_stats();
	altcp_recved(pcb, p->tot_len);
	if ((u8_t)buf[0] == 0x10) {      /* CONNECT -> CONNACK accepted */
		static const u8_t connack[] = { 0x20, 0x02, 0x00, 0x00 };
		altcp_write(pcb, connack, sizeof(connack), TCP_WRITE_FLAG_COPY);
		altcp_output(pcb);
	}
	pbuf_free(p);
	return ERR_OK;
}

static err_t broker_accept(void *arg, struct altcp_pcb *pcb, err_t err)
{
	if (err != ERR_OK || !pcb)
		return ERR_VAL;
	altcp_arg(pcb, arg);
	altcp_recv(pcb, broker_recv);
	return ERR_OK;
}

static void broker_listen(int idx, u16_t port)
{
	char kn[16], cn[16];
	size_t kl, cl;
	snprintf(kn, sizeof(kn), "srv%d.key", idx);
	snprintf(cn, sizeof(cn), "srv%d.crt", idx);
	char *k = slurp(kn, &kl), *c = slurp(cn, &cl);
	struct altcp_tls_config *conf =
		altcp_tls_create_config_server_privkey_cert((u8_t *)k, kl, NULL, 0, (u8_t *)c, cl);
	if (!conf) { fprintf(stderr, "server config %d failed\n", idx); exit(4); }
	struct altcp_pcb *l = altcp_tls_new(conf, IPADDR_TYPE_V4);
	altcp_bind(l, IP_ANY_TYPE, port);
	l = altcp_listen(l);
	altcp_arg(l, (void *)(intptr_t)idx);
	altcp_accept(l, broker_accept);
}

static int module_main(void)
{
	ip4_addr_t ours, his;
	lwip_init();
	ip4addr_aton("10.42.0.1", &ours);
	ip4addr_aton("10.42.0.2", &his);
	srv_ppp = pppos_create(&srv_netif, srv_out, srv_status, NULL);
	ppp_set_ipcp_ouraddr(srv_ppp, &ours);
	ppp_set_ipcp_hisaddr(srv_ppp, &his);
	ppp_listen(srv_ppp);
	for (int i = 1; i <= 4; i++)
		broker_listen(i, 8000 + i);
	save_stats();
	u32_t until = sys_now() + 120000;
	uint8_t b[512];
	while ((int32_t)(sys_now() - until) < 0) {
		ssize_t n = read(module_fd, b, sizeof(b));
		if (n > 0) pppos_input(srv_ppp, b, (int)n);
		sys_check_timeouts();
		usleep(500);
	}
	return 0;
}

/* ---------------- controller: real lwIP MQTT client ---------------- */
static int conn_result;   /* -1 pending, else mqtt_connection_status_t */

static void conn_cb(mqtt_client_t *c, void *arg, mqtt_connection_status_t st)
{
	(void)c; (void)arg;
	if (conn_result == -1)
		conn_result = st;
}

static void poll_ms(int ms)
{
	u32_t until = sys_now() + ms;
	while ((int32_t)(sys_now() - until) < 0) {
		netlink_poll();
		usleep(500);
	}
}

/* Connect the way src/mqtt.c does on the netlink build. Returns the MQTT
 * connection status, or -1 if no result within the time limit. */
static int try_broker(struct altcp_tls_config *tls, u16_t port, const char *host, int set_host)
{
	mqtt_client_t *client = mqtt_client_new();
	struct mqtt_connect_client_info_t ci;
	ip_addr_t broker;

	memset(&ci, 0, sizeof(ci));
	ci.client_id = "cubix-test";
	ci.client_user = "cubix";
	ci.client_pass = PASSWORD;
	ci.keep_alive = 60;
	ci.tls_config = tls;
	ipaddr_aton("10.42.0.1", &broker);
	conn_result = -1;
	err_t err = mqtt_client_connect(client, &broker, port, conn_cb, NULL, &ci);
	if (err == ERR_OK && set_host) {
		mbedtls_ssl_context *ssl = altcp_tls_context(client->conn);
		if (!ssl || mbedtls_ssl_set_hostname(ssl, host) != 0)
			err = ERR_VAL;
	}
	if (err != ERR_OK)
		return -2;
	u32_t until = sys_now() + 15000;
	uint32_t vflags = 0;
	while (conn_result == -1 && (int32_t)(sys_now() - until) < 0) {
		netlink_poll();
		mbedtls_ssl_context *ssl = client->conn ? altcp_tls_context(client->conn) : NULL;
		if (ssl)
			vflags = mbedtls_ssl_get_verify_result(ssl);
		usleep(500);
	}
	int r = conn_result;
	(void)vflags;   /* kept for debugging: print it to see why a handshake failed */
	mqtt_disconnect(client);
	poll_ms(300);
	mqtt_client_free(client);
	return r;
}

static void broker_stats(int port, int *data, int *pw)
{
	char p[512]; FILE *fp; int i, d, w;
	*data = *pw = -1;
	snprintf(p, sizeof(p), "%s/broker_stats", dir);
	if (!(fp = fopen(p, "r"))) return;
	while (fscanf(fp, "%d %d %d", &i, &d, &w) == 3)
		if (i == port) { *data = d; *pw = w; }
	fclose(fp);
}

int main(int argc, char **argv)
{
	int sv[2], set_host = 1, no_ca = 0;
	if (argc < 2) return 2;
	dir = argv[1];
	if (argc > 2 && !strcmp(argv[2], "nohost"))
		set_host = 0;
	if (argc > 2 && !strcmp(argv[2], "noca"))
		no_ca = 1, set_host = 0;   /* upstream behaviour without SYS:MQTT:CA */
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGPIPE, SIG_IGN);
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) return 2;
	wire_fd = sv[0]; module_fd = sv[1];
	fcntl(wire_fd, F_SETFL, O_NONBLOCK);
	fcntl(module_fd, F_SETFL, O_NONBLOCK);

	pid_t child = fork();       /* before any lwIP state exists */
	if (child == 0) {
		close(wire_fd);
		_exit(module_main());
	}

	netlink_init();
	struct netlink_status st;
	u32_t until = sys_now() + 30000;
	do { poll_ms(50); netlink_get_status(&st); }
	while (st.state != NETLINK_UP && (int32_t)(sys_now() - until) < 0);
	check("PPP link to the stand-in module is up", st.state == NETLINK_UP);
	poll_ms(500);

	size_t cal;
	char *ca = slurp("ca.pem", &cal);
	struct altcp_tls_config *tls = no_ca ? altcp_tls_create_config_client(NULL, 0)
	                                     : altcp_tls_create_config_client((u8_t *)ca, cal);
	check(no_ca ? "client TLS config (no CA)" : "client TLS config from the CA", tls != NULL);

	static const struct { u16_t port; int should_connect; const char *what; } cases[] = {
		{ 8001, 1, "trusted CA, right name: connects" },
		{ 8002, 0, "signed by another CA: refused" },
		{ 8003, 0, "trusted CA, wrong name: refused" },
		{ 8004, 0, "self-signed broker: refused" },
	};
	for (int i = 0; i < 4; i++) {
		int r = try_broker(tls, cases[i].port, "broker.test", set_host);
		int d, pw;
		poll_ms(300);
		broker_stats(i + 1, &d, &pw);
		if (no_ca) {
			/* unchanged legacy behaviour: no verification, every broker
			 * gets the connection (this is what the warning is about) */
			char what[80];
			snprintf(what, sizeof(what), "no CA, broker on port %u: connects (legacy, unverified)", cases[i].port);
			check(what, r == MQTT_CONNECT_ACCEPTED && pw == 1);
		} else if (cases[i].should_connect) {
			check(cases[i].what, r == MQTT_CONNECT_ACCEPTED);
			check("  ...and the broker received the CONNECT (with password)", pw == 1);
		} else {
			check(cases[i].what, r != MQTT_CONNECT_ACCEPTED);
			check("  ...and the broker never received any MQTT data or password", d == 0 && pw == 0);
		}
	}
	kill(child, SIGTERM);
	waitpid(child, NULL, 0);
	printf("%s (%d failure%s)\n", failures ? "FAILED" : "mqtt tls: all passed",
	       failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
