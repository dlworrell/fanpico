/* tls_cert.c
   CUBIX K80 (C20): the HTTPS certificate on the netlink build.

   SPDX-License-Identifier: GPL-3.0-or-later

   - First boot: if there is no certificate, make one. A new ECDSA P-256
     key is generated on the device (or the existing key.pem is kept) and a
     self-signed certificate is issued for it, so HTTPS works with no
     console step. Browsers warn about a self-signed certificate; the log
     line "HTTPS certificate created ... SHA256 ..." gives the fingerprint
     to compare with what the browser shows.
   - Certificate from a provider (your own CA, or a public one): SYS:TLS:CSR?
     prints a signing request for the device's key. Submit it, paste the
     issued certificate with SYS:TLS:CERT, reboot. The private key never
     leaves the device.
   - SYS:TLS:STATUS? shows who issued the certificate, its dates and
     fingerprint, and whether it matches the key.
   - Back to self-signed: SYS:TLS:CERT DELETE and reboot (the key is kept).

   Files: key.pem and cert.pem in flash, NUL-terminated as SYS:TLS:PKEY and
   SYS:TLS:CERT store them, which is what tls.c and mbedTLS expect.
*/

#include <stdio.h>
#include <string.h>
#include "fanpico.h"
#include "util_rp2.h"

#if NETLINK_PPP

#include "mbedtls/pk.h"
#include "mbedtls/ecp.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/x509_csr.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/sha256.h"
#include "mbedtls/oid.h"

#define KEY_FILE   "key.pem"
#define CERT_FILE  "cert.pem"
#define PEM_MAX    2048

/* Validity of the self-signed certificate. The clock is not set yet on
 * first boot (no NTP before the link is up), so fixed dates are used. */
#define SELF_NOT_BEFORE  "20250101000000"
#define SELF_NOT_AFTER   "20491231235959"

struct rng {
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context drbg;
};

static int rng_init(struct rng *r)
{
	static const char pers[] = "fanpico-tls-cert";

	mbedtls_entropy_init(&r->entropy);
	mbedtls_ctr_drbg_init(&r->drbg);
	return mbedtls_ctr_drbg_seed(&r->drbg, mbedtls_entropy_func, &r->entropy,
				     (const unsigned char *)pers, sizeof(pers) - 1);
}

static void rng_free(struct rng *r)
{
	mbedtls_ctr_drbg_free(&r->drbg);
	mbedtls_entropy_free(&r->entropy);
}

/* The name the certificate is issued for: the configured hostname, or
 * fanpico-<serial number>. */
static void device_name(char *name, size_t len)
{
	if (strlen(cfg->hostname) > 0)
		snprintf(name, len, "%s", cfg->hostname);
	else
		snprintf(name, len, "fanpico-%s", pico_serial_str());
}

/* SAN list: <name> and <name>.local. mbedTLS writes the list in reverse,
 * so <name>.local goes first here and <name> comes out first. */
struct san {
	mbedtls_x509_san_list node[2];
	char local[48];
};

static void make_san(struct san *s, const char *name)
{
	memset(s, 0, sizeof(*s));
	snprintf(s->local, sizeof(s->local), "%s.local", name);
	s->node[0].node.type = MBEDTLS_X509_SAN_DNS_NAME;
	s->node[0].node.san.unstructured_name.p = (unsigned char *)s->local;
	s->node[0].node.san.unstructured_name.len = strlen(s->local);
	s->node[0].next = &s->node[1];
	s->node[1].node.type = MBEDTLS_X509_SAN_DNS_NAME;
	s->node[1].node.san.unstructured_name.p = (unsigned char *)name;
	s->node[1].node.san.unstructured_name.len = strlen(name);
	s->node[1].next = NULL;
}

static int load_key(mbedtls_pk_context *pk, struct rng *r)
{
	char *buf = NULL;
	uint32_t size;
	int res;

	if (flash_read_file(&buf, &size, KEY_FILE))
		return -1;
	res = mbedtls_pk_parse_key(pk, (unsigned char *)buf, size, NULL, 0,
				   mbedtls_ctr_drbg_random, &r->drbg);
	memset(buf, 0, size);
	free(buf);
	return res;
}

static int load_cert(mbedtls_x509_crt *crt)
{
	char *buf = NULL;
	uint32_t size;
	int res;

	if (flash_read_file(&buf, &size, CERT_FILE))
		return -1;
	res = mbedtls_x509_crt_parse(crt, (unsigned char *)buf, size);
	free(buf);
	return res;
}

/* "AB:CD:..." SHA-256 of the certificate (DER), as browsers show it */
static const char *cert_fingerprint(const mbedtls_x509_crt *crt, char *out, size_t len)
{
	unsigned char h[32];
	size_t o = 0;

	mbedtls_sha256(crt->raw.p, crt->raw.len, h, 0);
	for (int i = 0; i < 32 && o + 3 < len; i++)
		o += snprintf(out + o, len - o, i ? ":%02X" : "%02X", h[i]);
	return out;
}

static int write_self_signed(mbedtls_pk_context *pk, struct rng *r, const char *name)
{
	mbedtls_x509write_cert crt;
	struct san san;
	char subject[96];
	unsigned char serial[16];
	unsigned char *pem;
	mbedtls_asn1_sequence eku;
	int res;

	if (!(pem = calloc(1, PEM_MAX)))
		return -1;
	snprintf(subject, sizeof(subject), "CN=%s,O=CUBIX K80 controller", name);
	make_san(&san, name);
	memset(&eku, 0, sizeof(eku));
	eku.buf.tag = MBEDTLS_ASN1_OID;
	eku.buf.p = (unsigned char *)MBEDTLS_OID_SERVER_AUTH;
	eku.buf.len = MBEDTLS_OID_SIZE(MBEDTLS_OID_SERVER_AUTH);

	mbedtls_x509write_crt_init(&crt);
	mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
	mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
	mbedtls_x509write_crt_set_subject_key(&crt, pk);
	mbedtls_x509write_crt_set_issuer_key(&crt, pk);
	res = mbedtls_ctr_drbg_random(&r->drbg, serial, sizeof(serial));
	serial[0] &= 0x7f;	/* positive */
	serial[0] |= 0x01;	/* and not zero */
	if (!res) res = mbedtls_x509write_crt_set_serial_raw(&crt, serial, sizeof(serial));
	if (!res) res = mbedtls_x509write_crt_set_subject_name(&crt, subject);
	if (!res) res = mbedtls_x509write_crt_set_issuer_name(&crt, subject);
	if (!res) res = mbedtls_x509write_crt_set_validity(&crt, SELF_NOT_BEFORE, SELF_NOT_AFTER);
	if (!res) res = mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1);
	if (!res) res = mbedtls_x509write_crt_set_key_usage(&crt, MBEDTLS_X509_KU_DIGITAL_SIGNATURE);
	if (!res) res = mbedtls_x509write_crt_set_ext_key_usage(&crt, &eku);
	if (!res) res = mbedtls_x509write_crt_set_subject_alternative_name(&crt, san.node);
	if (!res) res = mbedtls_x509write_crt_pem(&crt, pem, PEM_MAX,
						  mbedtls_ctr_drbg_random, &r->drbg);
	if (!res) res = flash_write_file((const char *)pem, strlen((char *)pem) + 1, CERT_FILE);
	mbedtls_x509write_crt_free(&crt);
	free(pem);
	return res;
}

int tls_ensure_server_cert(void)
{
	mbedtls_pk_context pk;
	struct rng r;
	char name[40];
	bool have_key = flash_file_size(KEY_FILE) > 0;
	bool have_cert = flash_file_size(CERT_FILE) > 0;
	int res;

	if (have_cert && have_key)
		return 0;
	if (have_cert) {
		/* a certificate without its key: leave it for the user to fix */
		log_msg(LOG_ERR, "HTTPS: certificate present but no private key"
			" (load it with SYS:TLS:PKEY, or delete the certificate)");
		return -1;
	}

	device_name(name, sizeof(name));
	mbedtls_pk_init(&pk);
	if ((res = rng_init(&r)))
		goto out;

	if (have_key) {
		/* keep the existing key (e.g. after SYS:TLS:CERT DELETE) */
		if ((res = load_key(&pk, &r))) {
			log_msg(LOG_ERR, "HTTPS: cannot read the private key (-0x%04x)", -res);
			goto out;
		}
	} else {
		unsigned char *pem = calloc(1, PEM_MAX);
		if (!pem) {
			res = -1;
			goto out;
		}
		res = mbedtls_pk_setup(&pk, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
		if (!res) res = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(pk),
						    mbedtls_ctr_drbg_random, &r.drbg);
		if (!res) res = mbedtls_pk_write_key_pem(&pk, pem, PEM_MAX);
		if (!res) res = flash_write_file((const char *)pem, strlen((char *)pem) + 1, KEY_FILE);
		memset(pem, 0, PEM_MAX);
		free(pem);
		if (res) {
			log_msg(LOG_ERR, "HTTPS: failed to create the private key (%d)", res);
			goto out;
		}
	}

	if ((res = write_self_signed(&pk, &r, name))) {
		log_msg(LOG_ERR, "HTTPS: failed to create the certificate (%d)", res);
		goto out;
	}

	{
		mbedtls_x509_crt crt;
		char fp[100];

		mbedtls_x509_crt_init(&crt);
		if (!load_cert(&crt))
			log_msg(LOG_NOTICE, "HTTPS certificate created (self-signed%s): CN=%s SHA256 %s",
				have_key ? ", existing key" : ", new key", name,
				cert_fingerprint(&crt, fp, sizeof(fp)));
		mbedtls_x509_crt_free(&crt);
	}
	res = 1;
out:
	mbedtls_pk_free(&pk);
	rng_free(&r);
	return res;
}

int tls_check_pair(void)
{
	mbedtls_pk_context pk;
	mbedtls_x509_crt crt;
	struct rng r;
	int res;

	mbedtls_pk_init(&pk);
	mbedtls_x509_crt_init(&crt);
	res = rng_init(&r);
	if (!res) res = load_key(&pk, &r);
	if (!res) res = load_cert(&crt);
	if (!res) res = mbedtls_pk_check_pair(&crt.pk, &pk, mbedtls_ctr_drbg_random, &r.drbg);
	mbedtls_x509_crt_free(&crt);
	mbedtls_pk_free(&pk);
	rng_free(&r);
	return res;
}

int tls_print_csr(void)
{
	mbedtls_pk_context pk;
	mbedtls_x509write_csr csr;
	struct rng r;
	struct san san;
	char name[40], subject[96];
	unsigned char *pem;
	int res;

	if (!(pem = calloc(1, PEM_MAX)))
		return -1;
	device_name(name, sizeof(name));
	snprintf(subject, sizeof(subject), "CN=%s,O=CUBIX K80 controller", name);
	make_san(&san, name);
	mbedtls_pk_init(&pk);
	mbedtls_x509write_csr_init(&csr);
	res = rng_init(&r);
	if (!res && (res = load_key(&pk, &r)))
		printf("No private key (it is created on first boot).\n");
	if (!res) {
		mbedtls_x509write_csr_set_md_alg(&csr, MBEDTLS_MD_SHA256);
		mbedtls_x509write_csr_set_key(&csr, &pk);
		res = mbedtls_x509write_csr_set_subject_name(&csr, subject);
	}
	if (!res) res = mbedtls_x509write_csr_set_subject_alternative_name(&csr, san.node);
	if (!res) res = mbedtls_x509write_csr_pem(&csr, pem, PEM_MAX,
						  mbedtls_ctr_drbg_random, &r.drbg);
	if (!res)
		printf("%s", (char *)pem);
	mbedtls_x509write_csr_free(&csr);
	mbedtls_pk_free(&pk);
	rng_free(&r);
	free(pem);
	return res;
}

/* C22: check a pasted MQTT broker CA certificate and show what it is.
 * Returns 0 if it parses as an X.509 certificate. */
int tls_check_ca_pem(const char *pem)
{
	mbedtls_x509_crt crt;
	char buf[160];
	int res;

	mbedtls_x509_crt_init(&crt);
	res = mbedtls_x509_crt_parse(&crt, (const unsigned char *)pem, strlen(pem) + 1);
	if (res == 0) {
		mbedtls_x509_dn_gets(buf, sizeof(buf), &crt.subject);
		printf("CA subject:  %s\n", buf);
		printf("Valid:       %04d-%02d-%02d to %04d-%02d-%02d\n",
		       crt.valid_from.year, crt.valid_from.mon, crt.valid_from.day,
		       crt.valid_to.year, crt.valid_to.mon, crt.valid_to.day);
		if (!crt.MBEDTLS_PRIVATE(ca_istrue))
			printf("Note: not marked as a CA certificate; it can only be used if"
			       " the broker presents exactly this certificate's issuer chain.\n");
	} else {
		printf("Not a valid certificate (-0x%04x).\n", -res);
	}
	mbedtls_x509_crt_free(&crt);
	return res;
}

int tls_print_status(void)
{
	mbedtls_x509_crt crt;
	char buf[160], fp[100];
	int res;

	mbedtls_x509_crt_init(&crt);
	if ((res = load_cert(&crt))) {
		printf("No certificate (one is created on the next boot).\n");
		mbedtls_x509_crt_free(&crt);
		return res;
	}
	mbedtls_x509_dn_gets(buf, sizeof(buf), &crt.subject);
	printf("Subject:     %s\n", buf);
	mbedtls_x509_dn_gets(buf, sizeof(buf), &crt.issuer);
	printf("Issuer:      %s\n", buf);
	printf("Type:        %s\n",
	       (crt.issuer_raw.len == crt.subject_raw.len &&
		!memcmp(crt.issuer_raw.p, crt.subject_raw.p, crt.subject_raw.len)) ?
	       "self-signed (made on this device or imported)" : "issued by a certificate authority");
	printf("Valid:       %04d-%02d-%02d to %04d-%02d-%02d\n",
	       crt.valid_from.year, crt.valid_from.mon, crt.valid_from.day,
	       crt.valid_to.year, crt.valid_to.mon, crt.valid_to.day);
	printf("SHA256:      %s\n", cert_fingerprint(&crt, fp, sizeof(fp)));
	printf("Matches key: %s\n", tls_check_pair() == 0 ? "yes" : "NO");
	mbedtls_x509_crt_free(&crt);
	return 0;
}

#endif /* NETLINK_PPP */
