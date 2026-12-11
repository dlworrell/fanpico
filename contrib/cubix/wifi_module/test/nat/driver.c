/* driver.c - runs the C21 NAT test: RP2350 <-PPP-> module <-Wi-Fi-> LAN
   SPDX-License-Identifier: GPL-3.0-or-later

   Starts rp_sim, module_sim and lan_sim on socketpairs (the UART is a
   stream, the "Wi-Fi" link carries one IP packet per message), then drives
   them over control channels and checks the results.
   Usage: driver <dir with the three programs> */
#define _GNU_SOURCE
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static const char *dir;
static int failures;
static int uart[2], wifi[2];
static struct sim { const char *name; pid_t pid; int ctl; } rp = { "rp", 0, -1 }, mod = { "module", 0, -1 }, lan = { "lan", 0, -1 };

static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	fflush(stdout);
	if (!ok) failures++;
}

static void start(struct sim *s, const char *prog, int a, int b)
{
	int cv[2];
	char p[512], fa[16], fb[16], fc[16];

	socketpair(AF_UNIX, SOCK_STREAM, 0, cv);
	s->pid = fork();
	if (s->pid == 0) {
		close(cv[0]);
		snprintf(p, sizeof(p), "%s/%s", dir, prog);
		snprintf(fa, sizeof(fa), "%d", a);
		snprintf(fb, sizeof(fb), "%d", b);
		snprintf(fc, sizeof(fc), "%d", cv[1]);
		if (b >= 0) execl(p, prog, fa, fb, fc, (char *)NULL);
		else execl(p, prog, fa, fc, (char *)NULL);
		_exit(127);
	}
	close(cv[1]);
	s->ctl = cv[0];
}

static void stop(struct sim *s)
{
	if (s->pid > 0) { kill(s->pid, SIGTERM); waitpid(s->pid, NULL, 0); s->pid = 0; }
	if (s->ctl >= 0) { close(s->ctl); s->ctl = -1; }
}

/* one command, one reply line */
static void ask(struct sim *s, char *out, size_t len, const char *fmt, ...)
{
	char cmd[300];
	size_t n = 0;
	va_list ap;

	va_start(ap, fmt); vsnprintf(cmd, sizeof(cmd) - 2, fmt, ap); va_end(ap);
	strcat(cmd, "\n");
	if (write(s->ctl, cmd, strlen(cmd)) < 0) { snprintf(out, len, "dead"); return; }
	while (n + 1 < len) {
		ssize_t r = read(s->ctl, out + n, 1);
		if (r <= 0) break;
		if (out[n] == '\n') break;
		n++;
	}
	out[n] = 0;
	cmd[strcspn(cmd, "\n")] = 0;
	printf("    %s: %s -> %s\n", s->name, cmd, out);
}

static int wait_up(int seconds)
{
	char r[100];
	for (int i = 0; i < seconds * 4; i++) {
		ask(&rp, r, sizeof(r), "up");
		if (!strncmp(r, "up 10.42.0.2", 12)) return 1;
		usleep(250000);
	}
	return 0;
}

static unsigned accepts(int port, char *peer)
{
	char r[100];
	unsigned n = 0;
	ask(&rp, r, sizeof(r), "peer %d", port);
	sscanf(r, "%u %63s", &n, peer);
	return n;
}

static unsigned dropped(void)
{
	char r[200];
	unsigned d = 0;
	ask(&mod, r, sizeof(r), "stats");
	char *p = strstr(r, "dropped=");
	if (p) sscanf(p, "dropped=%u", &d);
	return d;
}

int main(int argc, char **argv)
{
	char r[200], peer[64], peer2[64];
	unsigned a0, a1, d0;

	if (argc < 2) return 2;
	dir = argv[1];
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGPIPE, SIG_IGN);
	socketpair(AF_UNIX, SOCK_STREAM, 0, uart);
	socketpair(AF_UNIX, SOCK_SEQPACKET, 0, wifi);

	start(&mod, "module_sim", uart[1], wifi[0]);
	start(&lan, "lan_sim", wifi[1], -1);
	start(&rp, "rp_sim", uart[0], -1);

	/* 1. the link */
	check("PPP link up; the RP2350 is given 10.42.0.2", wait_up(30));
	ask(&rp, r, sizeof(r), "dns");
	check("the module passes its Wi-Fi DNS server to the RP2350", !strcmp(r, "192.168.50.53"));

	/* 2. forwards from an allowed client (192.168.50.10, in 192.168.50.0/28) */
	ask(&lan, r, sizeof(r), "tcp 192.168.50.1 443");
	a0 = accepts(443, peer);
	check("HTTPS (443) from an allow-listed client reaches the RP2350", !strcmp(r, "tcp ok") && a0 == 1);
	check("  ...and the RP2350 sees the client's real address (no source NAT)", !strcmp(peer, "192.168.50.10"));
	ask(&lan, r, sizeof(r), "tcp 192.168.50.1 22");
	a1 = accepts(22, peer);
	check("SSH (22) from an allow-listed client reaches the RP2350, real address kept",
	      !strcmp(r, "tcp ok") && a1 == 1 && !strcmp(peer, "192.168.50.10"));

	/* 3. a client not on the allow-list */
	ask(&lan, r, sizeof(r), "setip 192.168.50.99");
	d0 = dropped();
	ask(&lan, r, sizeof(r), "tcp 192.168.50.1 443");
	check("HTTPS from a client not on the allow-list gets no answer", strcmp(r, "tcp ok") != 0);
	ask(&lan, r, sizeof(r), "tcp 192.168.50.1 22");
	check("SSH from a client not on the allow-list gets no answer", strcmp(r, "tcp ok") != 0);
	check("  ...the RP2350 never saw either connection", accepts(443, peer) == 1 && accepts(22, peer2) == 1);
	check("  ...the module's filter dropped the packets", dropped() > d0);

	/* 4. ports that are not forwarded */
	ask(&lan, r, sizeof(r), "setip 192.168.50.10");
	ask(&lan, r, sizeof(r), "tcp 192.168.50.1 80");
	check("port 80 (not forwarded) is refused, even for an allowed client", strcmp(r, "tcp ok") != 0);
	check("  ...the RP2350's port-80 listener was never reached", accepts(80, peer) == 0);

	/* 5. routing straight to the RP2350 around the forwards */
	ask(&lan, r, sizeof(r), "tcp 10.42.0.2 80");
	check("a LAN host routing directly to 10.42.0.2:80 is blocked", strcmp(r, "tcp ok") != 0 && accepts(80, peer) == 0);
	ask(&lan, r, sizeof(r), "setip 192.168.50.99");
	ask(&lan, r, sizeof(r), "tcp 10.42.0.2 443");
	check("a refused client routing directly to 10.42.0.2:443 is blocked", strcmp(r, "tcp ok") != 0 && accepts(443, peer) == 1);
	ask(&lan, r, sizeof(r), "setip 192.168.50.10");
	ask(&lan, r, sizeof(r), "udp 10.42.0.2 7");
	ask(&rp, peer, sizeof(peer), "peer udp");
	check("UDP sent straight to 10.42.0.2 never reaches the RP2350", strcmp(r, "udp ok") != 0 && !strcmp(peer, "0.0.0.0"));

	/* 6. the RP2350's own outbound traffic is NAT'd */
	ask(&rp, r, sizeof(r), "tcp 192.168.50.10 7");
	ask(&lan, peer, sizeof(peer), "peer tcp");
	check("outbound TCP from the RP2350 works (MQTT, step-ca)", !strcmp(r, "tcp ok"));
	check("  ...and is NAT'd: the LAN sees the module's address", !strcmp(peer, "1 192.168.50.1"));
	ask(&rp, r, sizeof(r), "udp 192.168.50.10 7");
	ask(&lan, peer, sizeof(peer), "peer udp");
	check("outbound UDP from the RP2350 works (DNS, SNTP) and is NAT'd", !strcmp(r, "udp ok") && !strcmp(peer, "192.168.50.1"));

	/* 7. allow-list changes take effect at once */
	ask(&mod, r, sizeof(r), "console allow 192.168.50.99/32");
	ask(&lan, r, sizeof(r), "tcp 192.168.50.1 443");
	check("after 'allow 192.168.50.99/32', the old client is refused at once", strcmp(r, "tcp ok") != 0);
	ask(&lan, r, sizeof(r), "setip 192.168.50.99");
	ask(&lan, r, sizeof(r), "tcp 192.168.50.1 443");
	a0 = accepts(443, peer);
	check("  ...and the newly allowed client gets through", !strcmp(r, "tcp ok") && !strcmp(peer, "192.168.50.99"));
	ask(&mod, r, sizeof(r), "console forward 80:80");
	check("the console refuses to forward anything but HTTPS/SSH", !strncmp(r, "-1 ", 3));

	/* 8. the RP2350 reboots (a new PPP client on the same wire) */
	stop(&rp);
	start(&rp, "rp_sim", uart[0], -1);
	check("after the RP2350 restarts, the link comes back", wait_up(40));
	ask(&lan, r, sizeof(r), "tcp 192.168.50.1 443");
	a1 = accepts(443, peer);
	check("  ...and the forward works again (fresh RP2350, count 1)", !strcmp(r, "tcp ok") && a1 == 1 && !strcmp(peer, "192.168.50.99"));
	ask(&mod, r, sizeof(r), "stats");
	ask(&mod, r, sizeof(r), "portmaps");

	/* 9. the RP2350 is powered off for a while, then comes back */
	stop(&rp);
	{
		int gone = 0;
		for (int i = 0; i < 160 && !gone; i++) {   /* up to ~40 s: 3 missed echoes, then two 6 s Terminate-Requests */
			ask(&mod, r, sizeof(r), "stats");
			gone = !strncmp(r, "up=0", 4);
			if (!gone) usleep(250000);
		}
		check("with the RP2350 off, the module notices (LCP echo) and waits for it", gone);
	}
	start(&rp, "rp_sim", uart[0], -1);
	check("when the RP2350 is back, the link comes up again", wait_up(40));
	ask(&lan, r, sizeof(r), "tcp 192.168.50.1 443");
	a1 = accepts(443, peer);
	check("  ...and the forward works again", !strcmp(r, "tcp ok") && a1 == 1);
	ask(&mod, r, sizeof(r), "stats");

	stop(&rp); stop(&mod); stop(&lan);
	printf("%s (%d failure%s)\n", failures ? "FAILED" : "module NAT: all passed", failures,
	       failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
