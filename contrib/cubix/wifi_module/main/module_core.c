/* module_core.c - CUBIX K80 Wi-Fi module: policy and configuration (C21)

   SPDX-License-Identifier: GPL-3.0-or-later
*/
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "module_core.h"

#define IPPROTO_TCP_NUM 6

void core_defaults(struct core_cfg *c)
{
	memset(c, 0, sizeof(*c));
	c->version = CORE_CFG_VERSION;
	c->n_fwd = 2;
	c->fwd[0].ext_port = 443;
	c->fwd[0].int_port = 443;
	c->fwd[1].ext_port = 22;
	c->fwd[1].int_port = 22;
}

void core_format_ip(uint32_t a, char *out, size_t len)
{
	snprintf(out, len, "%u.%u.%u.%u", (unsigned)(a >> 24) & 255, (unsigned)(a >> 16) & 255,
		 (unsigned)(a >> 8) & 255, (unsigned)a & 255);
}

static uint32_t prefix_mask(uint8_t p)
{
	return p == 0 ? 0 : 0xFFFFFFFFu << (32 - p);
}

/* strict decimal number in [0, max]; advances *s */
static int parse_num(const char **s, unsigned max, unsigned *out)
{
	unsigned v = 0;
	int n = 0;

	while (isdigit((unsigned char)**s)) {
		v = v * 10 + (unsigned)(**s - '0');
		if (v > max || ++n > 5)
			return -1;
		(*s)++;
	}
	if (!n)
		return -1;
	*out = v;
	return 0;
}

int core_parse_cidr(const char *s, struct core_cidr *out)
{
	unsigned b, prefix = 32;
	uint32_t a = 0;

	while (*s == ' ')
		s++;
	for (int i = 0; i < 4; i++) {
		if (parse_num(&s, 255, &b))
			return -1;
		a = (a << 8) | b;
		if (i < 3 && *s++ != '.')
			return -1;
	}
	if (*s == '/') {
		s++;
		if (parse_num(&s, 32, &prefix))
			return -1;
	}
	while (*s == ' ')
		s++;
	if (*s)
		return -1;
	if (a & ~prefix_mask((uint8_t)prefix))
		return -1;   /* host bits set */
	out->addr = a;
	out->prefix = (uint8_t)prefix;
	return 0;
}

int core_set_allow(struct core_cfg *c, const char *list)
{
	struct core_cidr tmp[CORE_ALLOW_MAX];
	char buf[CORE_LINE_MAX], *tok, *save = NULL;
	int n = 0;

	if (!strcmp(list, "none")) {
		c->n_allow = 0;
		return 0;
	}
	if (strlen(list) >= sizeof(buf))
		return -1;
	strcpy(buf, list);
	for (tok = strtok_r(buf, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
		if (n == CORE_ALLOW_MAX || core_parse_cidr(tok, &tmp[n]))
			return -1;
		n++;
	}
	if (!n)
		return -1;
	memcpy(c->allow, tmp, sizeof(tmp[0]) * n);
	c->n_allow = (uint8_t)n;
	return 0;
}

int core_set_forwards(struct core_cfg *c, const char *list)
{
	struct core_fwd tmp[CORE_FWD_MAX];
	char buf[CORE_LINE_MAX], *tok, *save = NULL;
	int n = 0;

	if (strlen(list) >= sizeof(buf))
		return -1;
	strcpy(buf, list);
	for (tok = strtok_r(buf, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
		const char *s = tok;
		unsigned e, i;

		while (*s == ' ')
			s++;
		if (n == CORE_FWD_MAX || parse_num(&s, 65535, &e) || *s++ != ':'
		    || parse_num(&s, 65535, &i) || *s || e == 0)
			return -1;
		if (i != 443 && i != 22)
			return -1;   /* only HTTPS and SSH (C19) */
		for (int k = 0; k < n; k++)
			if (tmp[k].ext_port == e)
				return -1;
		tmp[n].ext_port = (uint16_t)e;
		tmp[n].int_port = (uint16_t)i;
		n++;
	}
	if (!n)
		return -1;
	memcpy(c->fwd, tmp, sizeof(tmp[0]) * n);
	c->n_fwd = (uint8_t)n;
	return 0;
}

bool core_allowed(const struct core_cfg *c, uint32_t src)
{
	for (int i = 0; i < c->n_allow; i++)
		if ((src & prefix_mask(c->allow[i].prefix)) == c->allow[i].addr)
			return true;
	return false;
}

bool core_in_link_subnet(uint32_t a)
{
	return (a & 0xFFFFFF00u) == (CORE_PPP_MODULE_IP & 0xFFFFFF00u);
}

bool core_drop_inbound(const struct core_cfg *c, uint8_t ip_proto, uint16_t dst_port,
		       uint32_t src, uint32_t dst)
{
	if (core_in_link_subnet(dst))
		return true;
	if (ip_proto != IPPROTO_TCP_NUM)
		return false;
	for (int i = 0; i < c->n_fwd; i++)
		if (c->fwd[i].ext_port == dst_port)
			return !core_allowed(c, src);
	return false;
}

int core_validate(const struct core_cfg *c)
{
	if (c->version != CORE_CFG_VERSION || c->n_allow > CORE_ALLOW_MAX
	    || c->n_fwd == 0 || c->n_fwd > CORE_FWD_MAX
	    || memchr(c->ssid, 0, sizeof(c->ssid)) == NULL
	    || memchr(c->pass, 0, sizeof(c->pass)) == NULL)
		return -1;
	for (int i = 0; i < c->n_allow; i++)
		if (c->allow[i].prefix > 32 || (c->allow[i].addr & ~prefix_mask(c->allow[i].prefix)))
			return -1;
	for (int i = 0; i < c->n_fwd; i++)
		if (!c->fwd[i].ext_port || (c->fwd[i].int_port != 443 && c->fwd[i].int_port != 22))
			return -1;
	return 0;
}

static void show(const struct core_cfg *c, char *out, size_t len)
{
	size_t n = 0;
	char ip[16];

	n += snprintf(out + n, len - n, "wifi: %s (password %s)\n",
		      c->ssid[0] ? c->ssid : "(not set)", c->pass[0] ? "set" : "not set");
	n += snprintf(out + n, len - n, "allow:");
	if (!c->n_allow)
		n += snprintf(out + n, len - n, " none (nothing gets in)");
	for (int i = 0; i < c->n_allow && n < len; i++) {
		core_format_ip(c->allow[i].addr, ip, sizeof(ip));
		n += snprintf(out + n, len - n, "%s%s/%u", i ? "," : " ", ip, c->allow[i].prefix);
	}
	n += snprintf(out + n, len - n, "\nforward:");
	for (int i = 0; i < c->n_fwd && n < len; i++)
		n += snprintf(out + n, len - n, "%s%u:%u", i ? "," : " ", c->fwd[i].ext_port,
			      c->fwd[i].int_port);
	if (n < len)
		snprintf(out + n, len - n, " (TCP, to the RP2350 at 10.42.0.2)\n");
}

int core_console(struct core_cfg *c, const char *line, char *out, size_t outlen)
{
	char buf[CORE_LINE_MAX], *cmd, *arg, *save = NULL;

	out[0] = 0;
	if (strlen(line) >= sizeof(buf)) {
		snprintf(out, outlen, "error: line too long\n");
		return -1;
	}
	strcpy(buf, line);
	buf[strcspn(buf, "\r\n")] = 0;
	if (!(cmd = strtok_r(buf, " ", &save)))
		return 0;
	arg = strtok_r(NULL, "", &save);
	while (arg && *arg == ' ')
		arg++;

	if (!strcmp(cmd, "show")) {
		show(c, out, outlen);
		return 0;
	}
	if (!strcmp(cmd, "wifi")) {
		char *ssid = arg ? strtok_r(arg, " ", &save) : NULL;
		char *pass = ssid ? strtok_r(NULL, " ", &save) : NULL;
		if (!ssid || strlen(ssid) > CORE_SSID_MAX || (pass && strlen(pass) > CORE_PASS_MAX)
		    || (pass && strlen(pass) < 8) || strtok_r(NULL, " ", &save)) {
			snprintf(out, outlen, "error: wifi <ssid> [password, 8-%d characters]\n",
				 CORE_PASS_MAX);
			return -1;
		}
		strcpy(c->ssid, ssid);
		strcpy(c->pass, pass ? pass : "");
		snprintf(out, outlen, "ok (not saved: use save)\n");
		return 1;
	}
	if (!strcmp(cmd, "allow")) {
		if (!arg || core_set_allow(c, arg)) {
			snprintf(out, outlen, "error: allow <a.b.c.d/n>[,...] (max %d), or allow none\n",
				 CORE_ALLOW_MAX);
			return -1;
		}
		snprintf(out, outlen, "ok, in effect now (not saved: use save)\n");
		return 1;
	}
	if (!strcmp(cmd, "forward")) {
		if (!arg || core_set_forwards(c, arg)) {
			snprintf(out, outlen, "error: forward <ext>:<443|22>[,...] (max %d)\n",
				 CORE_FWD_MAX);
			return -1;
		}
		snprintf(out, outlen, "ok, in effect now (not saved: use save)\n");
		return 1;
	}
	if (!strcmp(cmd, "save"))
		return 2;
	if (!strcmp(cmd, "reboot"))
		return 3;
	if (!strcmp(cmd, "help")) {
		snprintf(out, outlen, "show | wifi <ssid> [password] | allow <cidr,...>|none | "
			 "forward <ext>:<443|22>,... | save | reboot\n");
		return 0;
	}
	snprintf(out, outlen, "error: unknown command (try help)\n");
	return -1;
}
