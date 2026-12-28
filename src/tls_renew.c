/* tls_renew.c - renew the HTTPS certificate from step-ca (CUBIX K80, C23)

   Copyright (C) 2026 CUBIX K80 project contributors
   SPDX-License-Identifier: GPL-3.0-or-later

   Netlink build only. Renew-only: the controller never creates a new key
   or asks for a new identity. It renews the certificate it already has,
   the way `step ca renew` does:

   - POST /1.0/renew to step-ca over TLS, authenticated by the current
     certificate and the existing private key (mutual TLS). The key never
     leaves the controller. step-ca's certificate must chain to the root
     loaded with SYS:TLS:RENEW:CA and match the configured server name.
   - The new chain is accepted only if its leaf carries our public key and
     it chains to that root.
   - Renew at half of the remaining lifetime when the clock is set (SNTP),
     otherwise at half of the certificate's lifetime counted from when it
     was received. On failure, retry with back-off.
   - C24: each renewed chain is saved to flash (cert.pem), so a reboot
     comes back with the latest certificate. The write happens from
     tls_renew_poll(), outside lwIP callbacks.
   - C24: once the certificate has expired (clock set by SNTP), mutual TLS
     can no longer work, so the controller renews with a token instead,
     as `step ca renew` does: a JWT signed with the same key, carrying the
     expired chain in its x5cInsecure header (iss step-ca-client/1.0, sub
     = the certificate's CN, aud https://<server>/1.0/renew, valid 5
     minutes). step-ca accepts it only with allowRenewalAfterExpiry.
     Still renew-only: same key, same identity.
   - Hot reload: the HTTPS server's mbedTLS config gets a certificate
     callback that hands the newest certificate to every new handshake.
     Open sessions are not affected (a TLS session does not need the
     server certificate after its handshake). The previous certificate is
     kept until the next renewal, so a handshake that was in progress
     during a renewal still finds its certificate.

   Files (flash):
     stepca-root.pem   step-ca root certificate (SYS:TLS:RENEW:CA)
     stepca.cfg        "host[:port]" of step-ca (SYS:TLS:RENEW:SERVER)
     key.pem, cert.pem the HTTPS key and enrollment certificate (C20)
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "fanpico.h"
#include "netlink.h"
#include "cJSON.h"
#include "lwip/altcp.h"
#include "lwip/altcp_tls.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"
#include "lwip/sys.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/sha256.h"
#include "mbedtls/base64.h"
#include "mbedtls/asn1.h"
#include "mbedtls/oid.h"

#ifdef TLS_RENEW_ROOT_FILE
#define RENEW_ROOT_FILE  TLS_RENEW_ROOT_FILE
#else
#define RENEW_ROOT_FILE  "stepca-root.pem"
#endif
#define RENEW_CFG_FILE   "stepca.cfg"
#define RENEW_KEY_FILE   "key.pem"
#define RENEW_CERT_FILE  "cert.pem"
#define RENEW_PORT       443
#define RENEW_RX_MAX     12288
#define RENEW_OP_TIMEOUT_MS  30000
#ifndef TLS_RENEW_FIRST_DELAY_S
#define TLS_RENEW_FIRST_DELAY_S 10   /* after boot: renew the flash certificate */
#endif
#define RENEW_MIN_DELAY_S  10
#define RENEW_BACKOFF_MIN_S 15
#define RENEW_BACKOFF_MAX_S 600
#define CLOCK_VALID_AFTER 1735689600 /* 2025-01-01: SNTP has set the clock */
#define TOKEN_LIFETIME_S  300

enum renew_state { R_IDLE, R_RESOLVING, R_CONNECTING, R_WAITING };

static struct {
	bool configured;
	char host[64];
	u16_t port;
	char *root_pem;          /* NUL-terminated */
	char *key_pem;           /* NUL-terminated */
	mbedtls_pk_context key;
	bool key_ok;
	char *cur_pem;           /* current chain, used for client authentication */
	mbedtls_x509_crt slot[2];/* renewed chains: current and previous */
	int cur;
	bool have_renewed;
	char serial[64];
	int64_t not_before, not_after;
	uint64_t got_ms;
	uint64_t next_ms;
	uint32_t backoff_s;
	unsigned renewals, failures;
	char last_err[96];
	bool expired_logged;
	bool save_pending;       /* C24: write cur_pem to flash from the poll loop */
	unsigned saves, save_failures;
	unsigned by_token;       /* renewals done with an after-expiry token */
	bool use_token;          /* the attempt in progress uses a token */
	char *token;
	enum renew_state st;
	struct altcp_pcb *pcb;
	struct altcp_tls_config *ccfg;
	char *rx;
	size_t rx_len;
	uint64_t op_deadline;
	ip_addr_t ip;
} R;

/* 64-bit milliseconds from lwIP's 32-bit sys_now(), which wraps after
 * 49 days. Called often enough (every poll) to see every wrap. */
static uint64_t now_ms(void)
{
	static u32_t last;
	static uint64_t acc;
	u32_t n = sys_now();

	acc += (u32_t)(n - last);
	last = n;
	return acc;
}

static bool clock_valid(void)
{
	return time(NULL) > CLOCK_VALID_AFTER;
}

/* days since 1970-01-01 (proleptic Gregorian) */
static int64_t days_from_civil(int y, int m, int d)
{
	y -= m <= 2;
	int64_t era = (y >= 0 ? y : y - 399) / 400;
	int64_t yoe = y - era * 400;
	int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

static int64_t x509_epoch(const mbedtls_x509_time *t)
{
	return days_from_civil(t->year, t->mon, t->day) * 86400
		+ t->hour * 3600 + t->min * 60 + t->sec;
}

static char *read_file(const char *name)
{
	char *buf = NULL, *s;
	uint32_t len = 0;

	if (flash_read_file(&buf, &len, name) || !buf)
		return NULL;
	if (!(s = malloc(len + 1))) {
		free(buf);
		return NULL;
	}
	memcpy(s, buf, len);
	s[len] = 0;
	free(buf);
	return s;
}

static void note_cert(const mbedtls_x509_crt *crt)
{
	size_t i, n = 0;

	for (i = 0; i < crt->serial.len && n + 3 < sizeof(R.serial); i++)
		n += snprintf(R.serial + n, sizeof(R.serial) - n, "%02X", crt->serial.p[i]);
	R.not_before = x509_epoch(&crt->valid_from);
	R.not_after = x509_epoch(&crt->valid_to);
}

/* When to try next after a certificate was received at R.got_ms */
static void schedule_renewal(void)
{
	int64_t delay;

	if (clock_valid()) {
		int64_t remaining = R.not_after - (int64_t)time(NULL);
		delay = remaining > 0 ? remaining / 2 : 0;
	} else {
		delay = (R.not_after - R.not_before) / 2;
	}
	if (delay < RENEW_MIN_DELAY_S)
		delay = RENEW_MIN_DELAY_S;
	R.next_ms = R.got_ms + (uint64_t)delay * 1000;
	R.backoff_s = 0;
}

/* ---- HTTPS server: hand the newest certificate to each handshake ---- */

static int renew_cert_cb(mbedtls_ssl_context *ssl)
{
	if (R.have_renewed && R.key_ok)
		return mbedtls_ssl_set_hs_own_cert(ssl, &R.slot[R.cur], &R.key);
	return 0;   /* use the configured (flash) certificate */
}

struct altcp_tls_config *tls_renew_server_config(void)
{
	struct altcp_tls_config *c = tls_server_config();

	if (!c)
		return NULL;
	/* struct altcp_tls_config is private to the Pico SDK's (and lwIP's)
	 * altcp_tls_mbedtls.c; its first member is the mbedtls_ssl_config, so
	 * a pointer to the struct is a pointer to that member. The C23 test
	 * fails (the new certificate is not served) if this ever changes. */
	mbedtls_ssl_conf_cert_cb((mbedtls_ssl_config *)c, renew_cert_cb);
	return c;
}

/* ---- accepting a new chain ---- */

static int same_public_key(mbedtls_pk_context *a, mbedtls_pk_context *b)
{
	unsigned char da[160], db[160];
	int la = mbedtls_pk_write_pubkey_der(a, da, sizeof(da));
	int lb = mbedtls_pk_write_pubkey_der(b, db, sizeof(db));

	/* the DER is written at the end of the buffer */
	return la > 0 && la == lb && !memcmp(da + sizeof(da) - la, db + sizeof(db) - lb, la);
}

/* Check a renewed chain and, if it is good, make it the certificate for new
 * handshakes. Returns 0 on success. */
int tls_renew_install_chain(const char *pem)
{
	mbedtls_x509_crt crt, root;
	uint32_t flags = 0;
	int idx, res;

	if (!R.key_ok || !R.root_pem) {
		snprintf(R.last_err, sizeof(R.last_err), "not configured");
		return -1;
	}
	mbedtls_x509_crt_init(&crt);
	mbedtls_x509_crt_init(&root);
	res = mbedtls_x509_crt_parse(&crt, (const unsigned char *)pem, strlen(pem) + 1);
	if (res) {
		snprintf(R.last_err, sizeof(R.last_err), "new certificate does not parse (-0x%04x)", -res);
		goto out;
	}
	if (!same_public_key(&crt.pk, &R.key)) {
		snprintf(R.last_err, sizeof(R.last_err), "new certificate is not for our key");
		res = -1;
		goto out;
	}
	res = mbedtls_x509_crt_parse(&root, (const unsigned char *)R.root_pem, strlen(R.root_pem) + 1);
	if (!res)
		res = mbedtls_x509_crt_verify(&crt, &root, NULL, NULL, &flags, NULL, NULL);
	if (res) {
		snprintf(R.last_err, sizeof(R.last_err),
			"new certificate does not chain to the step-ca root (flags 0x%lx)",
			(unsigned long)flags);
		goto out;
	}

	/* install: replace the older of the two slots */
	idx = R.have_renewed ? !R.cur : 0;
	mbedtls_x509_crt_free(&R.slot[idx]);
	mbedtls_x509_crt_init(&R.slot[idx]);
	res = mbedtls_x509_crt_parse(&R.slot[idx], (const unsigned char *)pem, strlen(pem) + 1);
	if (res) {
		snprintf(R.last_err, sizeof(R.last_err), "out of memory");
		goto out;
	}
	R.cur = idx;
	R.have_renewed = true;
	free(R.cur_pem);
	R.cur_pem = strdup(pem);
	note_cert(&R.slot[idx]);
	R.got_ms = now_ms();
	R.renewals++;
	if (R.use_token)
		R.by_token++;
	R.save_pending = true;
	R.expired_logged = false;
	R.last_err[0] = 0;
	schedule_renewal();
	log_msg(LOG_NOTICE, "TLS: certificate renewed, serial %s, next renewal in %lu s",
		R.serial, (unsigned long)((R.next_ms - R.got_ms) / 1000));
out:
	mbedtls_x509_crt_free(&crt);
	mbedtls_x509_crt_free(&root);
	return res;
}

/* Parse step-ca's HTTP response to POST /1.0/renew. Returns 0 if a new
 * certificate was installed. */
int tls_renew_handle_response(const char *resp, size_t len)
{
	const char *body;
	cJSON *json = NULL, *chain, *item;
	char *pem = NULL;
	size_t pem_len = 0;
	int status = 0, res = -1;

	(void)len;
	if (sscanf(resp, "HTTP/%*d.%*d %d", &status) != 1 || !(body = strstr(resp, "\r\n\r\n"))) {
		snprintf(R.last_err, sizeof(R.last_err), "bad HTTP response");
		return -1;
	}
	body += 4;
	json = cJSON_Parse(body);
	if (status != 200 && status != 201) {
		item = json ? cJSON_GetObjectItem(json, "message") : NULL;
		snprintf(R.last_err, sizeof(R.last_err), "step-ca refused (HTTP %d%s%.60s)", status,
			cJSON_IsString(item) ? ": " : "", cJSON_IsString(item) ? item->valuestring : "");
		goto out;
	}
	if (!json) {
		snprintf(R.last_err, sizeof(R.last_err), "bad JSON in response");
		goto out;
	}
	/* certChain: leaf first, then intermediates; older servers: crt + ca */
	chain = cJSON_GetObjectItem(json, "certChain");
	if (cJSON_IsArray(chain) && cJSON_GetArraySize(chain) > 0) {
		cJSON_ArrayForEach(item, chain) {
			if (cJSON_IsString(item))
				pem_len += strlen(item->valuestring) + 1;
		}
	} else {
		item = cJSON_GetObjectItem(json, "crt");
		if (cJSON_IsString(item))
			pem_len += strlen(item->valuestring) + 1;
		item = cJSON_GetObjectItem(json, "ca");
		if (cJSON_IsString(item))
			pem_len += strlen(item->valuestring) + 1;
		chain = NULL;
	}
	if (!pem_len || !(pem = calloc(1, pem_len + 1))) {
		snprintf(R.last_err, sizeof(R.last_err), "no certificate in response");
		goto out;
	}
	if (chain) {
		cJSON_ArrayForEach(item, chain) {
			if (cJSON_IsString(item)) {
				strcat(pem, item->valuestring);
				if (pem[strlen(pem) - 1] != '\n')
					strcat(pem, "\n");
			}
		}
	} else {
		const char *names[] = { "crt", "ca" };
		for (int i = 0; i < 2; i++) {
			item = cJSON_GetObjectItem(json, names[i]);
			if (cJSON_IsString(item)) {
				strcat(pem, item->valuestring);
				if (pem[strlen(pem) - 1] != '\n')
					strcat(pem, "\n");
			}
		}
	}
	res = tls_renew_install_chain(pem);
out:
	free(pem);
	cJSON_Delete(json);
	return res;
}

/* ---- C24: renewal token for an expired certificate ---- */

/* base64url without padding; returns the length, or -1 */
static int b64url(const unsigned char *in, size_t len, char *out, size_t outsz)
{
	size_t n, i;

	if (mbedtls_base64_encode((unsigned char *)out, outsz, &n, in, len))
		return -1;
	while (n && out[n - 1] == '=')
		n--;
	for (i = 0; i < n; i++) {
		if (out[i] == '+')
			out[i] = '-';
		else if (out[i] == '/')
			out[i] = '_';
	}
	out[n] = 0;
	return (int)n;
}

/* DER ECDSA signature -> the 64-byte r||s that JWS ES256 uses */
static int ecdsa_der_to_raw(const unsigned char *der, size_t len, unsigned char raw[64])
{
	unsigned char *p = (unsigned char *)der;
	const unsigned char *end = der + len;
	size_t l;

	if (mbedtls_asn1_get_tag(&p, end, &l, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE))
		return -1;
	for (int i = 0; i < 2; i++) {
		if (mbedtls_asn1_get_tag(&p, end, &l, MBEDTLS_ASN1_INTEGER))
			return -1;
		while (l > 32 && *p == 0) {
			p++;
			l--;
		}
		if (l > 32)
			return -1;
		memset(raw + i * 32, 0, 32 - l);
		memcpy(raw + i * 32 + 32 - l, p, l);
		p += l;
	}
	return 0;
}

static const mbedtls_x509_buf *subject_cn(const mbedtls_x509_crt *crt)
{
	const mbedtls_x509_name *n;

	for (n = &crt->subject; n; n = n->next) {
		if (!MBEDTLS_OID_CMP(MBEDTLS_OID_AT_CN, &n->oid))
			return &n->val;
	}
	return NULL;
}

/* A renewal token for the current chain, signed with our key; malloc'd.
 * Needs the clock (SNTP). */
char *tls_renew_token(void)
{
	static const char pers[] = "fanpico-tls-renew";
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context drbg;
	mbedtls_x509_crt chain;
	const mbedtls_x509_crt *c;
	const mbedtls_x509_buf *cn;
	unsigned char hash[32], sig[80], raw[64], jti[16];
	char *hdr = NULL, *claims = NULL, *tok = NULL, *b64 = NULL;
	size_t hdr_sz, slen, toklen;
	char sub[64], jtihex[33];
	int64_t now = (int64_t)time(NULL);
	int n, ok = 0;

	mbedtls_x509_crt_init(&chain);
	mbedtls_entropy_init(&entropy);
	mbedtls_ctr_drbg_init(&drbg);
	if (!clock_valid() || !R.key_ok || !R.cur_pem
	    || mbedtls_x509_crt_parse(&chain, (const unsigned char *)R.cur_pem,
				      strlen(R.cur_pem) + 1)
	    || !(cn = subject_cn(&chain)) || cn->len >= sizeof(sub)
	    || mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
				     (const unsigned char *)pers, sizeof(pers) - 1)
	    || mbedtls_ctr_drbg_random(&drbg, jti, sizeof(jti))) {
		snprintf(R.last_err, sizeof(R.last_err), "cannot make a renewal token");
		goto out;
	}
	memcpy(sub, cn->p, cn->len);
	sub[cn->len] = 0;
	for (int i = 0; i < 16; i++)
		snprintf(jtihex + 2 * i, 3, "%02x", jti[i]);

	/* header: {"alg":"ES256","typ":"JWT","x5cInsecure":["<std b64 DER>",...]} */
	hdr_sz = 64;
	for (c = &chain; c && c->raw.len; c = c->next)
		hdr_sz += (c->raw.len + 2) / 3 * 4 + 4;
	if (!(hdr = malloc(hdr_sz)) || !(b64 = malloc(hdr_sz)))
		goto oom;
	strcpy(hdr, "{\"alg\":\"ES256\",\"typ\":\"JWT\",\"x5cInsecure\":[");
	for (c = &chain; c && c->raw.len; c = c->next) {
		size_t bl;
		if (mbedtls_base64_encode((unsigned char *)b64, hdr_sz, &bl, c->raw.p, c->raw.len))
			goto oom;
		b64[bl] = 0;
		strcat(hdr, c == &chain ? "\"" : ",\"");
		strcat(hdr, b64);
		strcat(hdr, "\"");
	}
	strcat(hdr, "]}");
	if (!(claims = malloc(400)))
		goto oom;
	snprintf(claims, 400, "{\"aud\":\"https://%s:%u/1.0/renew\",\"iss\":\"step-ca-client/1.0\","
		 "\"sub\":\"%s\",\"iat\":%lld,\"nbf\":%lld,\"exp\":%lld,\"jti\":\"%s\"}",
		 R.host, R.port, sub, (long long)now, (long long)now,
		 (long long)(now + TOKEN_LIFETIME_S), jtihex);

	toklen = (strlen(hdr) + strlen(claims)) * 4 / 3 + 200;
	if (!(tok = malloc(toklen)))
		goto oom;
	if ((n = b64url((unsigned char *)hdr, strlen(hdr), tok, toklen)) < 0)
		goto oom;
	tok[n++] = '.';
	if (b64url((unsigned char *)claims, strlen(claims), tok + n, toklen - n) < 0)
		goto oom;
	/* sign "<header>.<claims>" with ES256 */
	if (mbedtls_sha256((unsigned char *)tok, strlen(tok), hash, 0)
	    || mbedtls_pk_sign(&R.key, MBEDTLS_MD_SHA256, hash, sizeof(hash), sig, sizeof(sig),
			       &slen, mbedtls_ctr_drbg_random, &drbg)
	    || ecdsa_der_to_raw(sig, slen, raw)) {
		snprintf(R.last_err, sizeof(R.last_err), "cannot sign the renewal token");
		goto out;
	}
	n = strlen(tok);
	tok[n++] = '.';
	if (b64url(raw, sizeof(raw), tok + n, toklen - n) < 0)
		goto oom;
	ok = 1;
	goto out;
oom:
	snprintf(R.last_err, sizeof(R.last_err), "out of memory (renewal token)");
out:
	free(hdr);
	free(claims);
	free(b64);
	if (!ok) {
		free(tok);
		tok = NULL;
	}
	mbedtls_x509_crt_free(&chain);
	mbedtls_ctr_drbg_free(&drbg);
	mbedtls_entropy_free(&entropy);
	return tok;
}

/* ---- renewal client ---- */

/* The client config is freed only from tls_renew_poll(), never inside an
 * lwIP callback: after an error callback lwIP still frees the TLS session,
 * and mbedTLS may look at the config while doing so. */
static void free_client_config(void)
{
	if (R.ccfg && !R.pcb) {
		altcp_tls_free_config(R.ccfg);
		R.ccfg = NULL;
	}
}

static void end_connection(void)
{
	if (R.pcb) {
		altcp_arg(R.pcb, NULL);
		altcp_recv(R.pcb, NULL);
		altcp_err(R.pcb, NULL);
		if (altcp_close(R.pcb) != ERR_OK)
			altcp_abort(R.pcb);
		R.pcb = NULL;
	}
	free(R.rx);
	R.rx = NULL;
	R.rx_len = 0;
	free(R.token);
	R.token = NULL;
	R.st = R_IDLE;
}

static void renew_failed(const char *why)
{
	uint32_t cap = (uint32_t)((R.not_after - R.not_before) / 8);

	end_connection();
	if (why)
		snprintf(R.last_err, sizeof(R.last_err), "%s", why);
	R.failures++;
	if (cap < 30)
		cap = 30;
	if (cap > RENEW_BACKOFF_MAX_S)
		cap = RENEW_BACKOFF_MAX_S;
	R.backoff_s = R.backoff_s ? R.backoff_s * 2 : RENEW_BACKOFF_MIN_S;
	if (R.backoff_s > cap)
		R.backoff_s = cap;
	R.next_ms = now_ms() + (uint64_t)R.backoff_s * 1000;
	log_msg(LOG_WARNING, "TLS: certificate renewal failed: %s; retry in %lu s",
		R.last_err, (unsigned long)R.backoff_s);
	if (R.use_token && !R.expired_logged) {
		R.expired_logged = true;
		log_msg(LOG_ERR, "TLS: the certificate has expired and renewal with a"
			" token failed; step-ca needs allowRenewalAfterExpiry, or load a"
			" new certificate with SYS:TLS:CERT.");
	}
}

/* Fail from inside a callback of pcb: abort it (the caller returns ERR_ABRT) */
static void fail_in_callback(struct altcp_pcb *pcb, const char *why)
{
	altcp_arg(pcb, NULL);
	altcp_recv(pcb, NULL);
	altcp_err(pcb, NULL);
	altcp_abort(pcb);
	R.pcb = NULL;
	renew_failed(why);
}

static void renew_done(void)
{
	int res;

	if (!R.rx_len) {
		renew_failed("connection closed without a response");
		return;
	}
	R.rx[R.rx_len] = 0;
	res = tls_renew_handle_response(R.rx, R.rx_len);
	if (res) {
		renew_failed(NULL);
		return;
	}
	end_connection();
}

static err_t renew_recv(void *arg, struct altcp_pcb *pcb, struct pbuf *p, err_t err)
{
	(void)arg;
	(void)err;
	if (!p) {
		renew_done();
		return ERR_OK;
	}
	if (R.rx_len + p->tot_len >= RENEW_RX_MAX) {
		pbuf_free(p);
		fail_in_callback(pcb, "response too large");
		return ERR_ABRT;
	}
	pbuf_copy_partial(p, R.rx + R.rx_len, p->tot_len, 0);
	R.rx_len += p->tot_len;
	altcp_recved(pcb, p->tot_len);
	pbuf_free(p);
	return ERR_OK;
}

static void renew_err(void *arg, err_t err)
{
	char why[48];

	(void)arg;
	R.pcb = NULL;   /* already freed by lwIP */
	snprintf(why, sizeof(why), "connection to step-ca failed (%d)", err);
	renew_failed(why);
}

static err_t renew_connected(void *arg, struct altcp_pcb *pcb, err_t err)
{
	char *req;
	size_t sz = 200 + (R.token ? strlen(R.token) : 0);
	int n;
	err_t werr;

	(void)arg;
	if (err != ERR_OK) {
		fail_in_callback(pcb, "TLS connection to step-ca failed");
		return ERR_ABRT;
	}
	if (!(req = malloc(sz))) {
		fail_in_callback(pcb, "out of memory");
		return ERR_ABRT;
	}
	/* HTTP/1.0: no chunked encoding; step-ca closes when done. With an
	 * expired certificate the token takes the place of mutual TLS. */
	n = snprintf(req, sz, "POST /1.0/renew HTTP/1.0\r\nHost: %s\r\n%s%s%s"
		"Accept: application/json\r\nContent-Length: 0\r\n\r\n", R.host,
		R.token ? "Authorization: Bearer " : "", R.token ? R.token : "",
		R.token ? "\r\n" : "");
	werr = altcp_write(pcb, req, n, TCP_WRITE_FLAG_COPY);
	free(req);
	if (werr != ERR_OK) {
		fail_in_callback(pcb, "cannot send the request");
		return ERR_ABRT;
	}
	altcp_output(pcb);
	R.st = R_WAITING;
	return ERR_OK;
}

static void renew_connect(void)
{
	mbedtls_ssl_context *ssl;

	free_client_config();
	/* C24: an expired certificate can't authenticate a TLS handshake;
	 * renew with a token signed by our key instead */
	R.use_token = clock_valid() && (int64_t)time(NULL) >= R.not_after;
	if (R.use_token) {
		if (!(R.token = tls_renew_token())) {
			renew_failed(NULL);
			return;
		}
		R.ccfg = altcp_tls_create_config_client((const u8_t *)R.root_pem,
							strlen(R.root_pem) + 1);
	} else {
		R.ccfg = altcp_tls_create_config_client_2wayauth(
			(const u8_t *)R.root_pem, strlen(R.root_pem) + 1,
			(const u8_t *)R.key_pem, strlen(R.key_pem) + 1, NULL, 0,
			(const u8_t *)R.cur_pem, strlen(R.cur_pem) + 1);
	}
	if (!R.ccfg) {
		renew_failed("cannot load the root, key or certificate");
		return;
	}
	if (!(R.pcb = altcp_tls_new(R.ccfg, IP_GET_TYPE(&R.ip)))) {
		renew_failed("out of memory");
		return;
	}
	/* the name step-ca's certificate is checked against */
	ssl = altcp_tls_context(R.pcb);
	if (!ssl || mbedtls_ssl_set_hostname(ssl, R.host) != 0) {
		renew_failed("cannot set the TLS host name");
		return;
	}
	if (!(R.rx = malloc(RENEW_RX_MAX))) {
		renew_failed("out of memory");
		return;
	}
	altcp_arg(R.pcb, NULL);
	altcp_recv(R.pcb, renew_recv);
	altcp_err(R.pcb, renew_err);
	R.st = R_CONNECTING;
	if (altcp_connect(R.pcb, &R.ip, R.port, renew_connected) != ERR_OK)
		renew_failed("cannot connect to step-ca");
}

static void renew_dns_cb(const char *name, const ip_addr_t *ip, void *arg)
{
	(void)name;
	(void)arg;
	if (R.st != R_RESOLVING)
		return;
	if (!ip) {
		renew_failed("cannot resolve the step-ca host name");
		return;
	}
	ip_addr_copy(R.ip, *ip);
	renew_connect();
}

static void renew_start(void)
{
	err_t err;

	R.op_deadline = now_ms() + RENEW_OP_TIMEOUT_MS;
	if (ipaddr_aton(R.host, &R.ip)) {
		renew_connect();
		return;
	}
	R.st = R_RESOLVING;
	err = dns_gethostbyname(R.host, &R.ip, renew_dns_cb, NULL);
	if (err == ERR_OK)
		renew_connect();
	else if (err != ERR_INPROGRESS)
		renew_failed("cannot resolve the step-ca host name");
}

/* ---- setup, polling, status ---- */

static int parse_server(const char *s, char *host, size_t hlen, u16_t *port)
{
	const char *c;
	size_t n;

	while (*s == ' ' || *s == '\t')
		s++;
	n = strcspn(s, ":\r\n \t");
	if (n == 0 || n >= hlen)
		return -1;
	memcpy(host, s, n);
	host[n] = 0;
	*port = RENEW_PORT;
	c = s + n;
	if (*c == ':') {
		long p = strtol(c + 1, NULL, 10);
		if (p <= 0 || p > 65535)
			return -1;
		*port = (u16_t)p;
	}
	return 0;
}

void tls_renew_init(void)
{
	char *s;
	mbedtls_x509_crt crt;

	memset(&R, 0, sizeof(R));
	mbedtls_pk_init(&R.key);
	mbedtls_x509_crt_init(&R.slot[0]);
	mbedtls_x509_crt_init(&R.slot[1]);
	now_ms();

	if ((s = read_file(RENEW_CFG_FILE))) {
		if (parse_server(s, R.host, sizeof(R.host), &R.port))
			R.host[0] = 0;
		free(s);
	}
	R.root_pem = read_file(RENEW_ROOT_FILE);
	R.key_pem = read_file(RENEW_KEY_FILE);
	R.cur_pem = read_file(RENEW_CERT_FILE);
	if (R.key_pem && mbedtls_pk_parse_key(&R.key, (const unsigned char *)R.key_pem,
			strlen(R.key_pem) + 1, NULL, 0, NULL, NULL) == 0)
		R.key_ok = true;
	if (R.cur_pem) {
		mbedtls_x509_crt_init(&crt);
		if (mbedtls_x509_crt_parse(&crt, (const unsigned char *)R.cur_pem,
				strlen(R.cur_pem) + 1) == 0)
			note_cert(&crt);
		mbedtls_x509_crt_free(&crt);
	}
	if (!R.host[0] && !R.root_pem)
		return;   /* renewal not set up: nothing to say */
	if (!R.host[0] || !R.root_pem || !R.key_ok || !R.cur_pem) {
		log_msg(LOG_WARNING, "TLS: certificate renewal not started: needs %s",
			!R.host[0] ? "SYS:TLS:RENEW:SERVER" : !R.root_pem ? "SYS:TLS:RENEW:CA"
			: "a key and certificate");
		return;
	}
	R.configured = true;
	R.next_ms = now_ms() + TLS_RENEW_FIRST_DELAY_S * 1000;
	log_msg(LOG_NOTICE, "TLS: certificate renewal from %s:%u enabled", R.host, R.port);
}

void tls_renew_poll(void)
{
	uint64_t now = now_ms();

	if (!R.configured)
		return;
	netlink_lwip_lock();
	if (R.st == R_IDLE)
		free_client_config();
	if (R.st != R_IDLE && now > R.op_deadline)
		renew_failed("step-ca did not answer in time");
	else if (R.st == R_IDLE && now >= R.next_ms)
		renew_start();
	netlink_lwip_unlock();

	/* C24: keep the latest certificate across reboots (not from inside an
	 * lwIP callback, and not holding the lwIP lock while flash is written) */
	if (R.save_pending && R.cur_pem) {
		R.save_pending = false;
		if (flash_write_file(R.cur_pem, strlen(R.cur_pem) + 1, RENEW_CERT_FILE)) {
			R.save_failures++;
			log_msg(LOG_ERR, "TLS: cannot save the renewed certificate to flash");
		} else {
			R.saves++;
		}
	}
}

void tls_renew_now(void)
{
	R.next_ms = now_ms();
}

/* for tests */
void tls_renew_get(unsigned *renewals, unsigned *failures, const char **serial)
{
	if (renewals)
		*renewals = R.renewals;
	if (failures)
		*failures = R.failures;
	if (serial)
		*serial = R.serial;
}

void tls_renew_get_c24(unsigned *by_token, unsigned *saves, const char **last_err)
{
	if (by_token)
		*by_token = R.by_token;
	if (saves)
		*saves = R.saves;
	if (last_err)
		*last_err = R.last_err;
}

int tls_renew_print_status(void)
{
	uint64_t now = now_ms();

	if (!R.configured) {
		printf("Renewal: not enabled (needs SYS:TLS:RENEW:SERVER and SYS:TLS:RENEW:CA)\n");
		return 0;
	}
	printf("Renewal: step-ca at %s:%u\n", R.host, R.port);
	printf("Serving: %s certificate, serial %s\n",
		R.have_renewed ? "renewed" : "flash", R.serial);
	printf("Lifetime: %ld s", (long)(R.not_after - R.not_before));
	if (clock_valid())
		printf(", %ld s left", (long)(R.not_after - (int64_t)time(NULL)));
	printf("\n");
	if (R.st != R_IDLE)
		printf("Next renewal: in progress\n");
	else
		printf("Next renewal: in %lu s\n",
			(unsigned long)(R.next_ms > now ? (R.next_ms - now) / 1000 : 0));
	printf("Renewals: %u (%u with a token after expiry), failures: %u\n",
		R.renewals, R.by_token, R.failures);
	printf("Saved to flash: %u%s\n", R.saves,
		R.save_failures ? " (some saves failed)" : "");
	if (R.last_err[0])
		printf("Last error: %s\n", R.last_err);
	return 0;
}

int tls_renew_set_server(const char *arg)
{
	char host[64];
	u16_t port;
	char buf[80];

	if (!arg || !arg[0])
		return flash_write_file("", 1, RENEW_CFG_FILE) ? -1 : 0;
	if (parse_server(arg, host, sizeof(host), &port))
		return -1;
	snprintf(buf, sizeof(buf), "%s:%u", host, port);
	return flash_write_file(buf, strlen(buf) + 1, RENEW_CFG_FILE) ? -1 : 0;
}

int tls_renew_print_server(void)
{
	char *s = read_file(RENEW_CFG_FILE);

	printf("%s\n", s ? s : "");
	free(s);
	return 0;
}
