/* renew_test.c - host test of step-ca certificate renewal (CUBIX K80, C23)

   SPDX-License-Identifier: GPL-3.0-or-later

   Controller side (parent): the real src/tls_renew.c, lwIP, the Pico SDK's
   altcp_tls and mbedTLS (firmware config) over the real C18 PPP client. It
   runs a TLS echo server on port 443 with tls_renew_server_config(), the
   config the HTTPS server uses, and renews from a real step-ca.

   Module side (forked child): lwIP PPP server, a TCP forwarder from
   10.42.0.1:9443 to the real step-ca on the host, and a TLS client that
   connects to the controller on request:
     probe   new connection; report the certificate serial it was given
     open    open a long-lived session; report its serial
     ping    send data on that session; report whether it echoed
     block / unblock   make step-ca unreachable / reachable again
   The client trusts only the step-ca root and checks the name cubix-k80,
   so a probe also proves the served chain is valid.

   Modes (C24):
     full             the C23 checks, plus: every renewal saved to flash
     reboot           a new start on the same flash: the saved (renewed)
                      certificate is served from boot and renewed normally
     expired-refused  the certificate has expired and step-ca does not
                      allow renewal after expiry: the token is refused
     expired          the same, with allowRenewalAfterExpiry: renewed with
                      a token, served and saved

   Usage: renew_test <flash dir> <unit dir> <step-ca port> [mode]
*/

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <stdarg.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* a blocking connect to the host's loopback (before lwIP's headers, which
 * define their own htons and friends) */
static int connect_loopback(int port)
{
	struct sockaddr_in a;
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_port = htons(port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof(a))) {
		close(fd);
		fd = -1;
	}
	return fd;
}
#undef htons
#undef ntohs
#undef htonl
#undef ntohl

#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/tcp.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tls.h"
#include "netif/ppp/pppos.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/platform_time.h"

#include "fanpico.h"
#include "netlink.h"
#include "netlink_port.h"

static int wire_fd = -1, module_fd = -1, ctl_parent = -1, ctl_child = -1;
static const char *flashdir, *unitdir;
static int ca_port;
static int failures = 0;

/* ---------------- platform stubs ---------------- */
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

static char logbuf[16384];
void log_msg(int priority, const char *format, ...)
{
	va_list ap;
	char line[512];
	(void)priority;
	va_start(ap, format);
	vsnprintf(line, sizeof(line), format, ap);
	va_end(ap);
	printf("    log: %s\n", line);
	if (strlen(logbuf) + strlen(line) + 2 < sizeof(logbuf)) {
		strcat(logbuf, line);
		strcat(logbuf, "\n");
	}
}

/* flash = a directory; files read back NUL-terminated, as the firmware
 * writes them (strlen + 1) */
int flash_read_file(char **buf, uint32_t *size, const char *f)
{
	char p[512]; FILE *fp; long n;
	snprintf(p, sizeof(p), "%s/%s", flashdir, f);
	if (!(fp = fopen(p, "rb")))
		return -2;
	fseek(fp, 0, SEEK_END); n = ftell(fp); rewind(fp);
	*buf = calloc(1, n + 1);
	*size = fread(*buf, 1, n, fp) + 1;
	fclose(fp);
	return 0;
}
int flash_write_file(const char *buf, uint32_t size, const char *f)
{
	char p[512]; FILE *fp;
	snprintf(p, sizeof(p), "%s/%s", flashdir, f);
	if (!(fp = fopen(p, "wb")))
		return -5;
	fwrite(buf, 1, size, fp);
	fclose(fp);
	return 0;
}

/* as src/tls.c */
struct altcp_tls_config *tls_server_config(void)
{
	char *key = NULL, *cert = NULL;
	uint32_t ks, cs;
	struct altcp_tls_config *c = NULL;
	if (!flash_read_file(&cert, &cs, "cert.pem") && !flash_read_file(&key, &ks, "key.pem"))
		c = altcp_tls_create_config_server_privkey_cert((u8_t *)key, ks, NULL, 0, (u8_t *)cert, cs);
	free(key);
	free(cert);
	return c;
}

static char *slurp(const char *d, const char *name)
{
	char p[512]; FILE *fp; long n; char *b;
	snprintf(p, sizeof(p), "%s/%s", d, name);
	if (!(fp = fopen(p, "rb"))) { perror(p); exit(3); }
	fseek(fp, 0, SEEK_END); n = ftell(fp); rewind(fp);
	b = calloc(1, n + 1);
	if (fread(b, 1, n, fp) != (size_t)n) exit(3);
	fclose(fp);
	return b;
}

static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	fflush(stdout);
	if (!ok) failures++;
}

/* ================= module (child) ================= */
static ppp_pcb *srv_ppp;
static struct netif srv_netif;
static int blocked;

static u32_t srv_out(ppp_pcb *p, const void *d, u32_t l, void *c)
{
	(void)p; (void)c;
	ssize_t r = write(module_fd, d, l); (void)r;
	return l;
}
static void srv_status(ppp_pcb *p, int e, void *c) { (void)p; (void)e; (void)c; }

static void reply(const char *fmt, ...)
{
	char b[256]; va_list ap; ssize_t r;
	va_start(ap, fmt);
	vsnprintf(b, sizeof(b) - 1, fmt, ap);
	va_end(ap);
	strcat(b, "\n");
	r = write(ctl_child, b, strlen(b)); (void)r;
}

/* --- forwarder 10.42.0.1:9443 -> 127.0.0.1:ca_port --- */
#define NFWD 4
static struct fwd { struct tcp_pcb *pcb; int fd; } fwds[NFWD];

static void fwd_free(struct fwd *f, int abort_pcb)
{
	if (f->pcb) {
		tcp_arg(f->pcb, NULL); tcp_recv(f->pcb, NULL); tcp_err(f->pcb, NULL);
		if (abort_pcb) tcp_abort(f->pcb); else if (tcp_close(f->pcb) != ERR_OK) tcp_abort(f->pcb);
	}
	if (f->fd >= 0) close(f->fd);
	f->pcb = NULL; f->fd = -1;
}

static err_t fwd_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
	struct fwd *f = arg;
	(void)err;
	if (!p) { fwd_free(f, 0); return ERR_OK; }
	for (struct pbuf *q = p; q; q = q->next) {
		size_t off = 0;
		while (off < q->len) {
			ssize_t n = write(f->fd, (char *)q->payload + off, q->len - off);
			if (n > 0) off += n;
			else if (n < 0 && errno == EAGAIN) usleep(200);
			else { pbuf_free(p); fwd_free(f, 1); return ERR_ABRT; }
		}
	}
	tcp_recved(pcb, p->tot_len);
	pbuf_free(p);
	return ERR_OK;
}
static void fwd_err(void *arg, err_t err) { struct fwd *f = arg; (void)err; f->pcb = NULL; fwd_free(f, 0); }

static err_t fwd_accept(void *arg, struct tcp_pcb *pcb, err_t err)
{
	int i, fd;
	(void)arg;
	if (err != ERR_OK || !pcb) return ERR_VAL;
	for (i = 0; i < NFWD && fwds[i].pcb; i++) ;
	if (blocked || i == NFWD) { tcp_abort(pcb); return ERR_ABRT; }
	if ((fd = connect_loopback(ca_port)) < 0) {
		tcp_abort(pcb); return ERR_ABRT;
	}
	fcntl(fd, F_SETFL, O_NONBLOCK);
	fwds[i].pcb = pcb; fwds[i].fd = fd;
	tcp_arg(pcb, &fwds[i]); tcp_recv(pcb, fwd_recv); tcp_err(pcb, fwd_err);
	return ERR_OK;
}

static void fwd_poll(void)
{
	char b[1400];
	for (int i = 0; i < NFWD; i++) {
		struct fwd *f = &fwds[i];
		if (!f->pcb) continue;
		u16_t room = tcp_sndbuf(f->pcb);
		if (room == 0) continue;
		ssize_t n = read(f->fd, b, room < sizeof(b) ? room : sizeof(b));
		if (n > 0) { tcp_write(f->pcb, b, n, TCP_WRITE_FLAG_COPY); tcp_output(f->pcb); }
		else if (n == 0) fwd_free(f, 0);
	}
}

/* --- TLS client towards the controller --- */
static struct altcp_tls_config *cli_conf;
static char leaf_serial[64];
static struct altcp_pcb *probe_pcb, *long_pcb;
static int probe_kind;          /* 1 probe, 2 open */
static u32_t probe_deadline;
static int waiting_pong;

static int vrfy_cb(void *d, mbedtls_x509_crt *crt, int depth, uint32_t *flags)
{
	(void)d; (void)flags;
	if (depth == 0) {
		size_t n = 0;
		leaf_serial[0] = 0;
		for (size_t i = 0; i < crt->serial.len && n + 3 < sizeof(leaf_serial); i++)
			n += snprintf(leaf_serial + n, sizeof(leaf_serial) - n, "%02X", crt->serial.p[i]);
	}
	return 0;
}

static err_t cli_recv(void *arg, struct altcp_pcb *pcb, struct pbuf *p, err_t err)
{
	(void)arg; (void)err;
	if (!p) {
		if (pcb == long_pcb) { long_pcb = NULL; if (waiting_pong) { waiting_pong = 0; reply("pong closed"); } }
		altcp_close(pcb);
		return ERR_OK;
	}
	char b[64];
	u16_t n = pbuf_copy_partial(p, b, sizeof(b) - 1, 0);
	b[n] = 0;
	altcp_recved(pcb, p->tot_len);
	pbuf_free(p);
	if (pcb == long_pcb && waiting_pong) {
		waiting_pong = 0;
		reply(strstr(b, "ping") ? "pong ok" : "pong bad");
	}
	return ERR_OK;
}

static void cli_err(void *arg, err_t err)
{
	struct altcp_pcb *pcb = arg;
	if (pcb == probe_pcb) { probe_pcb = NULL; reply("serial none (err %d)", err); }
	if (pcb == long_pcb) { long_pcb = NULL; if (waiting_pong) { waiting_pong = 0; reply("pong error %d", err); } }
}

static err_t cli_connected(void *arg, struct altcp_pcb *pcb, err_t err)
{
	(void)arg;
	if (pcb != probe_pcb) return ERR_OK;
	probe_pcb = NULL;
	if (err != ERR_OK) { reply("serial none (connect %d)", err); return ERR_OK; }
	reply("serial %s", leaf_serial);
	if (probe_kind == 2) {
		long_pcb = pcb;
	} else {
		altcp_arg(pcb, NULL); altcp_err(pcb, NULL); altcp_recv(pcb, NULL);
		altcp_close(pcb);
	}
	return ERR_OK;
}

static void cli_start(int kind)
{
	ip_addr_t dst;
	struct altcp_pcb *pcb;
	ipaddr_aton("10.42.0.2", &dst);
	pcb = altcp_tls_new(cli_conf, IPADDR_TYPE_V4);
	mbedtls_ssl_set_hostname(altcp_tls_context(pcb), "cubix-k80");
	leaf_serial[0] = 0;
	probe_pcb = pcb; probe_kind = kind; probe_deadline = sys_now() + 15000;
	altcp_arg(pcb, pcb); altcp_recv(pcb, cli_recv); altcp_err(pcb, cli_err);
	altcp_connect(pcb, &dst, 443, cli_connected);
}

static void handle_cmd(const char *c)
{
	if (!strcmp(c, "probe")) cli_start(1);
	else if (!strcmp(c, "open")) cli_start(2);
	else if (!strcmp(c, "ping")) {
		if (!long_pcb) { reply("pong nosession"); return; }
		waiting_pong = 1;
		altcp_write(long_pcb, "ping\n", 5, TCP_WRITE_FLAG_COPY);
		altcp_output(long_pcb);
	}
	else if (!strcmp(c, "block")) { blocked = 1; reply("blocked"); }
	else if (!strcmp(c, "unblock")) { blocked = 0; reply("unblocked"); }
	else reply("unknown");
}

static int module_main(void)
{
	ip4_addr_t ours, his;
	struct tcp_pcb *l;
	char cbuf[256]; size_t clen = 0;
	uint8_t b[1600];

	lwip_init();
	for (int i = 0; i < NFWD; i++) fwds[i].fd = -1;
	ip4addr_aton("10.42.0.1", &ours);
	ip4addr_aton("10.42.0.2", &his);
	srv_ppp = pppos_create(&srv_netif, srv_out, srv_status, NULL);
	ppp_set_ipcp_ouraddr(srv_ppp, &ours);
	ppp_set_ipcp_hisaddr(srv_ppp, &his);
	ppp_listen(srv_ppp);

	l = tcp_new();
	tcp_bind(l, IP_ANY_TYPE, 9443);
	l = tcp_listen(l);
	tcp_accept(l, fwd_accept);

	char *root = slurp(flashdir, "stepca-root.pem");
	cli_conf = altcp_tls_create_config_client((u8_t *)root, strlen(root) + 1);
	if (!cli_conf) { fprintf(stderr, "module: client config failed\n"); return 4; }
	/* first member of struct altcp_tls_config is the mbedtls_ssl_config */
	mbedtls_ssl_conf_verify((mbedtls_ssl_config *)cli_conf, vrfy_cb, NULL);

	for (;;) {
		ssize_t n = read(module_fd, b, sizeof(b));
		if (n > 0) pppos_input(srv_ppp, b, (int)n);
		n = read(ctl_child, cbuf + clen, sizeof(cbuf) - 1 - clen);
		if (n > 0) {
			clen += n; cbuf[clen] = 0;
			char *nl;
			while ((nl = strchr(cbuf, '\n'))) {
				*nl = 0; handle_cmd(cbuf);
				memmove(cbuf, nl + 1, strlen(nl + 1) + 1); clen = strlen(cbuf);
			}
		} else if (n == 0) {
			return 0;   /* parent gone */
		}
		if (probe_pcb && (int32_t)(sys_now() - probe_deadline) > 0) {
			struct altcp_pcb *p = probe_pcb;
			probe_pcb = NULL;
			altcp_arg(p, NULL); altcp_err(p, NULL); altcp_abort(p);
			reply("serial none (timeout)");
		}
		fwd_poll();
		sys_check_timeouts();
		usleep(300);
	}
}

/* ================= controller (parent) ================= */
static err_t echo_recv(void *arg, struct altcp_pcb *pcb, struct pbuf *p, err_t err)
{
	(void)arg; (void)err;
	if (!p) { altcp_close(pcb); return ERR_OK; }
	for (struct pbuf *q = p; q; q = q->next)
		altcp_write(pcb, q->payload, q->len, TCP_WRITE_FLAG_COPY);
	altcp_output(pcb);
	altcp_recved(pcb, p->tot_len);
	pbuf_free(p);
	return ERR_OK;
}
static err_t echo_accept(void *arg, struct altcp_pcb *pcb, err_t err)
{
	(void)arg;
	if (err != ERR_OK || !pcb) return ERR_VAL;
	altcp_recv(pcb, echo_recv);
	return ERR_OK;
}

static void poll_ms(int ms)
{
	u32_t until = sys_now() + ms;
	while ((int32_t)(sys_now() - until) < 0) {
		netlink_poll();
		tls_renew_poll();
		usleep(300);
	}
}

static char rbuf[512]; static size_t rlen;
/* send a command to the module; wait for its one-line reply */
static int cmd(const char *c, char *out, size_t outlen, int timeout_ms)
{
	ssize_t r = write(ctl_parent, c, strlen(c)); (void)r;
	r = write(ctl_parent, "\n", 1);
	u32_t until = sys_now() + timeout_ms;
	while ((int32_t)(sys_now() - until) < 0) {
		char *nl;
		ssize_t n = read(ctl_parent, rbuf + rlen, sizeof(rbuf) - 1 - rlen);
		if (n > 0) { rlen += n; rbuf[rlen] = 0; }
		if ((nl = strchr(rbuf, '\n'))) {
			*nl = 0;
			snprintf(out, outlen, "%s", rbuf);
			memmove(rbuf, nl + 1, strlen(nl + 1) + 1); rlen = strlen(rbuf);
			printf("    module: %s -> %s\n", c, out);
			return 0;
		}
		netlink_poll();
		tls_renew_poll();
		usleep(300);
	}
	snprintf(out, outlen, "timeout");
	return -1;
}

static unsigned renewals(void) { unsigned r; tls_renew_get(&r, NULL, NULL); return r; }
static unsigned fails(void) { unsigned f; tls_renew_get(NULL, &f, NULL); return f; }
static const char *cur_serial(void) { const char *s; tls_renew_get(NULL, NULL, &s); return s; }
static unsigned by_token(void) { unsigned t; tls_renew_get_c24(&t, NULL, NULL); return t; }
static unsigned saves(void) { unsigned v; tls_renew_get_c24(NULL, &v, NULL); return v; }
static const char *last_err(void) { const char *e; tls_renew_get_c24(NULL, NULL, &e); return e; }

/* serial of the certificate in the controller's flash, as tls_renew prints it */
static void flash_serial(char *out, size_t len)
{
	char *pem = slurp(flashdir, "cert.pem");
	mbedtls_x509_crt crt;
	size_t n = 0;

	out[0] = 0;
	mbedtls_x509_crt_init(&crt);
	if (!mbedtls_x509_crt_parse(&crt, (unsigned char *)pem, strlen(pem) + 1))
		for (size_t i = 0; i < crt.serial.len && n + 3 < len; i++)
			n += snprintf(out + n, len - n, "%02X", crt.serial.p[i]);
	mbedtls_x509_crt_free(&crt);
	free(pem);
}

static void put_file(const char *d, const char *name, const char *text)
{
	char p[512]; FILE *fp;
	snprintf(p, sizeof(p), "%s/%s", d, name);
	if ((fp = fopen(p, "w"))) { fputs(text, fp); fclose(fp); }
}

static int wait_renewals(unsigned n, int timeout_s)
{
	u32_t until = sys_now() + timeout_s * 1000;
	while (renewals() < n && (int32_t)(sys_now() - until) < 0)
		poll_ms(100);
	return renewals() >= n;
}

static void probe(char *serial, size_t len)
{
	char r[128];
	cmd("probe", r, sizeof(r), 20000);
	/* "" unless the handshake succeeded and gave a serial */
	snprintf(serial, len, "%s", strncmp(r, "serial ", 7) || !strncmp(r + 7, "none", 4) ? "" : r + 7);
}

static int ping_ok(void)
{
	char r[64];
	cmd("ping", r, sizeof(r), 10000);
	return !strcmp(r, "pong ok");
}

static void unit_tests(void)
{
	char *other_key = slurp(unitdir, "otherkey.crt");
	char *fake_ca = slurp(unitdir, "fakeca.crt");
	const char *s0 = cur_serial();
	char before[64];

	snprintf(before, sizeof(before), "%s", s0);
	check("unit: certificate for another key is refused", tls_renew_install_chain(other_key) != 0);
	check("unit: our key, but signed by another CA, is refused", tls_renew_install_chain(fake_ca) != 0);
	check("unit: garbage is refused", tls_renew_install_chain("-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n") != 0);
	const char *e401 = "HTTP/1.0 401 Unauthorized\r\nContent-Type: application/json\r\n\r\n"
		"{\"status\":401,\"message\":\"The request lacked necessary authorization to be completed.\"}";
	check("unit: an HTTP 401 from step-ca is refused", tls_renew_handle_response(e401, strlen(e401)) != 0);
	check("unit: refusals change nothing (serial, renewal count)",
	      !strcmp(before, cur_serial()) && renewals() == 0);
	/* C24: the after-expiry token has the JWS compact form header.claims.sig */
	char *tok = tls_renew_token();
	check("unit: a renewal token can be made (three JWS parts)",
	      tok && strchr(tok, '.') && strchr(strchr(tok, '.') + 1, '.')
	      && !strchr(strchr(strchr(tok, '.') + 1, '.') + 1, '.'));
	free(tok);
	free(other_key);
	free(fake_ca);
}

int main(int argc, char **argv)
{
	int sv[2], cv[2];
	char s0[64], s1[64], s2[64], s3[64], r[64], f[64];
	const char *mode = argc > 4 ? argv[4] : "full";

	if (argc < 4) return 2;
	flashdir = argv[1]; unitdir = argv[2]; ca_port = atoi(argv[3]);
	printf("--- mode: %s\n", mode);
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGPIPE, SIG_IGN);
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) || socketpair(AF_UNIX, SOCK_STREAM, 0, cv)) return 2;
	wire_fd = sv[0]; module_fd = sv[1]; ctl_parent = cv[0]; ctl_child = cv[1];
	fcntl(wire_fd, F_SETFL, O_NONBLOCK); fcntl(module_fd, F_SETFL, O_NONBLOCK);
	fcntl(ctl_parent, F_SETFL, O_NONBLOCK); fcntl(ctl_child, F_SETFL, O_NONBLOCK);

	pid_t child = fork();       /* before any lwIP state exists */
	if (child == 0) {
		close(wire_fd); close(ctl_parent);
		_exit(module_main());
	}
	close(module_fd); close(ctl_child);

	netlink_init();
	struct netlink_status st;
	u32_t until = sys_now() + 30000;
	do { poll_ms(50); netlink_get_status(&st); }
	while (st.state != NETLINK_UP && (int32_t)(sys_now() - until) < 0);
	check("PPP link to the stand-in module is up", st.state == NETLINK_UP);

	/* the HTTPS server's config, with the renewal certificate callback */
	tls_renew_init();
	struct altcp_tls_config *srv = tls_renew_server_config();
	check("server TLS config (flash key and enrollment certificate)", srv != NULL);
	struct altcp_pcb *l = altcp_tls_new(srv, IPADDR_TYPE_V4);
	altcp_bind(l, IP_ANY_TYPE, 443);
	l = altcp_listen(l);
	altcp_accept(l, echo_accept);

	if (!strcmp(mode, "reboot")) {
		/* C24: a reboot comes back with the last renewed certificate */
		char *last = slurp(unitdir, "last.serial");
		probe(s0, sizeof(s0));
		check("after a reboot, new connections get the last renewed certificate (from flash)",
		      s0[0] && !strcmp(s0, last));
		check("first renewal after the reboot, over mutual TLS", wait_renewals(1, 60) && by_token() == 0);
		probe(s1, sizeof(s1));
		check("  ...new connections get it", s1[0] && strcmp(s1, s0) && !strcmp(s1, cur_serial()));
		poll_ms(500);
		flash_serial(f, sizeof(f));
		check("  ...and it is saved to flash", saves() == 1 && !strcmp(f, cur_serial()));
		free(last);
		goto done;
	}
	if (!strcmp(mode, "expired-refused")) {
		char before[64];
		snprintf(before, sizeof(before), "%s", cur_serial());
		until = sys_now() + 40000;
		while (fails() < 1 && (int32_t)(sys_now() - until) < 0) poll_ms(100);
		check("expired certificate, step-ca without allowRenewalAfterExpiry: the token is refused",
		      fails() >= 1 && renewals() == 0 && strstr(last_err(), "refused"));
		printf("    last error: %s\n", last_err());
		flash_serial(f, sizeof(f));
		check("  ...and nothing changes (served and saved certificate)",
		      !strcmp(cur_serial(), before) && !strcmp(f, before) && saves() == 0);
		goto done;
	}
	if (!strcmp(mode, "expired")) {
		check("expired certificate: renewed with a token (allowRenewalAfterExpiry)",
		      wait_renewals(1, 60) && by_token() == 1);
		probe(s1, sizeof(s1));
		check("  ...new connections get the new certificate", s1[0] && !strcmp(s1, cur_serial()));
		poll_ms(500);
		flash_serial(f, sizeof(f));
		check("  ...and it is saved to flash", saves() == 1 && !strcmp(f, cur_serial()));
		goto done;
	}

	unit_tests();

	/* 1. before renewal: the enrollment certificate is served */
	probe(s0, sizeof(s0));
	check("before renewal: a new connection gets the enrollment certificate",
	      s0[0] && !strcmp(s0, cur_serial()));
	cmd("open", r, sizeof(r), 20000);
	check("a long-lived session opens with the same certificate",
	      s0[0] && !strncmp(r, "serial ", 7) && !strcmp(r + 7, s0));
	check("  ...and works", ping_ok());

	/* 2. first renewal (shortly after start) */
	check("first renewal from step-ca", wait_renewals(1, 60));
	probe(s1, sizeof(s1));
	check("after renewal: a new connection gets the NEW certificate",
	      s1[0] && strcmp(s1, s0) && !strcmp(s1, cur_serial()));
	check("the session opened before the renewal still works", ping_ok());

	/* 3. step-ca unreachable: retries with back-off, old certificate kept */
	cmd("block", r, sizeof(r), 5000);
	unsigned f0 = fails();
	tls_renew_now();
	until = sys_now() + 60000;
	while (fails() < f0 + 2 && (int32_t)(sys_now() - until) < 0) poll_ms(100);
	check("step-ca unreachable: renewal fails and is retried (2 failures)", fails() >= f0 + 2);
	probe(s2, sizeof(s2));
	check("  ...while the current certificate keeps being served", !strcmp(s2, s1));
	cmd("unblock", r, sizeof(r), 5000);
	check("step-ca back: a retry renews", wait_renewals(2, 90));
	probe(s2, sizeof(s2));
	check("  ...and new connections get that certificate",
	      s2[0] && strcmp(s2, s1) && !strcmp(s2, cur_serial()));
	check("the session from before the first renewal still works", ping_ok());

	/* 4. the next renewal comes on schedule (half the remaining lifetime) */
	/* half of ~3 min remaining is ~90 s; 150 s tells half-life from full lifetime */
	check("scheduled renewal at half-life, without being asked", wait_renewals(3, 150));
	probe(s3, sizeof(s3));
	check("  ...and new connections get that certificate",
	      s3[0] && strcmp(s3, s2) && !strcmp(s3, cur_serial()));
	check("the session from before every renewal still works", ping_ok());

	/* C24: each renewal was saved; flash holds the latest */
	poll_ms(500);
	flash_serial(f, sizeof(f));
	check("every renewal saved to flash; flash holds the latest certificate",
	      saves() == renewals() && !strcmp(f, cur_serial()));
	put_file(unitdir, "last.serial", cur_serial());

done:
	tls_renew_print_status();
	kill(child, SIGTERM);
	waitpid(child, NULL, 0);
	printf("%s (%d failure%s)\n", failures ? "FAILED" : "renewal: all passed",
	       failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
