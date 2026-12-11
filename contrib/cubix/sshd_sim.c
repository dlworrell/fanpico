/* sshd_sim.c - host test of the SSH rules in the netlink build (CUBIX K80, C19)

   SPDX-License-Identifier: GPL-3.0-or-later

   Compiles the real src/sshd.c and src/ssh_util.c with NETLINK_PPP=1
   against stubs_sshd/ (wolfSSH, pico-sshd and flash replaced), then checks:
   - first boot creates the ed25519 and ecdsa host keys, logs their
     fingerprints, and never makes RSA;
   - a later boot creates nothing;
   - one key type failing to generate or save does not stop the other;
   - only public-key users reach the login list: no password entry, even
     with a password set, and entries without a name or key are dropped;
   - login is required even when the configuration turns it off;
   - with no public keys configured the server is not started.
   Run by run_tests.sh.
*/

#define _GNU_SOURCE
#include <stdarg.h>
#include "fanpico.h"
#include "pico-sshd.h"
#include "wolfssh/keygen.h"

static struct fanpico_config config;
const struct fanpico_config *cfg = &config;
static int failures = 0;

static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok)
		failures++;
}

/* ---- log capture ---- */
static char logbuf[8192];
void log_msg(int priority, const char *format, ...)
{
	char line[512];
	va_list ap;
	(void)priority;
	va_start(ap, format);
	vsnprintf(line, sizeof(line), format, ap);
	va_end(ap);
	strncat(logbuf, line, sizeof(logbuf) - strlen(logbuf) - 2);
	strcat(logbuf, "\n");
}
static int logged(const char *s) { return strstr(logbuf, s) != NULL; }

/* ---- flash: a few named files, with injectable write failure ---- */
struct file { char name[32]; char data[256]; uint32_t size; int used; };
static struct file files[8];
static const char *fail_write_of = NULL;

static struct file *find(const char *n)
{
	for (int i = 0; i < 8; i++)
		if (files[i].used && !strcmp(files[i].name, n))
			return &files[i];
	return NULL;
}
int flash_file_size(const char *n) { struct file *f = find(n); return f ? (int)f->size : -2; }
int flash_read_file(char **buf, uint32_t *size, const char *n)
{
	struct file *f = find(n);
	if (!f)
		return -2;
	*buf = malloc(f->size);
	memcpy(*buf, f->data, f->size);
	*size = f->size;
	return 0;
}
int flash_write_file(const char *buf, uint32_t size, const char *n)
{
	if (fail_write_of && !strcmp(fail_write_of, n))
		return -5;
	struct file *f = find(n);
	for (int i = 0; !f && i < 8; i++)
		if (!files[i].used)
			f = &files[i];
	f->used = 1;
	strcpy(f->name, n);
	memcpy(f->data, buf, size);
	f->size = size;
	return 0;
}
int flash_delete_file(const char *n) { struct file *f = find(n); if (!f) return -2; f->used = 0; return 0; }

/* ---- key generation: fake keys, counted, injectable failure ---- */
static int made_ed25519, made_ecdsa;
static int fail_ecdsa;
int wolfSSH_MakeEd25519Key(byte *out, word32 outSz, word32 size)
{
	(void)outSz; (void)size;
	made_ed25519++;
	memcpy(out, "ED25519-KEY", 11);
	return 11;
}
int wolfSSH_MakeEcdsaKey(byte *out, word32 outSz, word32 size)
{
	(void)outSz; (void)size;
	made_ecdsa++;
	if (fail_ecdsa)
		return -1;
	memcpy(out, "ECDSA-P256-KEY", 14);
	return 14;
}

/* ---- pico-sshd ---- */
static ssh_server_t server;
static int server_started, pkeys_loaded;
ssh_server_t* ssh_server_new(size_t a, size_t b) { (void)a; (void)b; memset(&server, 0, sizeof(server)); return &server; }
bool ssh_server_start(ssh_server_t *st, bool stdio) { (void)st; (void)stdio; server_started = 1; return true; }
int ssh_server_add_priv_key(ssh_server_t *st, int type, const uint8_t *k, uint32_t l) { (void)st; (void)type; (void)k; (void)l; pkeys_loaded++; return 0; }
const char *ssh_server_get_pubkey_hash(const void *k, uint32_t l, char *s, uint32_t sl)
{
	snprintf(s, sl, "FP-%.*s", (int)l, (const char *)k);
	return s;
}
bool ssh_server_client_connected(ssh_server_t *st) { (void)st; return false; }
err_t ssh_server_get_client_ip(const ssh_server_t *st, ip_addr_t *ip, uint16_t *port) { (void)st; (void)ip; (void)port; return 0; }
err_t ssh_server_disconnect_client(ssh_server_t *st) { (void)st; return 0; }
const char *ssh_server_connection_state_name(ssh_connection_state_t s) { (void)s; return ""; }
int wolfCrypt_Init(void) { return 0; }
int wolfSSH_Init(void) { return WS_SUCCESS; }
void make_netmask(ip_addr_t *nm, uint8_t prefix) { nm->addr = prefix ? ~0u << (32 - prefix) : 0; }
const char *ipaddr_ntoa(const ip_addr_t *ip) { (void)ip; return "?"; }
char *base64encode_raw(const void *in, size_t len) { (void)in; (void)len; return NULL; }
int base64decode_raw(const void *in, size_t len, void **out) { (void)in; (void)len; (void)out; return -1; }
char *strncopy(char *d, const char *s, size_t n) { strncpy(d, s, n); d[n - 1] = 0; return d; }

/* ---- helpers ---- */
static void boot(void)
{
	logbuf[0] = 0;
	made_ed25519 = made_ecdsa = 0;
	server_started = pkeys_loaded = 0;
	sshserver_init();
}
static void wipe_flash(void) { memset(files, 0, sizeof(files)); }
static void set_key(int i, const char *user, int size)
{
	struct ssh_public_key *k = &config.ssh_pub_keys[i];
	strcpy(k->username, user);
	strcpy(k->type, "ssh-ed25519");
	memset(k->pubkey, 'A' + i, sizeof(k->pubkey));
	k->pubkey_size = size;
}
static const ssh_user_auth_entry_t *users(void) { return (const ssh_user_auth_entry_t *)server.auth_cb_ctx; }

int main(void)
{
	/* configuration that tries to weaken SSH: password set, auth off */
	strcpy(config.ssh_user, "admin");
	strcpy(config.ssh_pwhash, "$6$salt$hash");
	config.ssh_auth = false;
	set_key(0, "ops", 51);
	set_key(1, "", 51);       /* no user name: must be dropped */
	set_key(2, "backup", 0);  /* no key: must be dropped */
	set_key(3, "audit", 51);

	/* 1. first boot */
	wipe_flash();
	boot();
	check("first boot: ed25519 host key generated once", made_ed25519 == 1);
	check("first boot: ecdsa host key generated once", made_ecdsa == 1);
	check("first boot: both saved to flash",
	      flash_file_size("ssh-ed25519.der") == 11 && flash_file_size("ssh-ecdsa.der") == 14);
	check("first boot: no RSA key made", flash_file_size("ssh-rsa.der") < 0);
	check("first boot: fingerprints logged",
	      logged("SSH host key created: ed25519 SHA256:FP-ED25519-KEY") &&
	      logged("SSH host key created: ecdsa SHA256:FP-ECDSA-P256-KEY"));
	check("first boot: server loads both keys and starts", pkeys_loaded == 2 && server_started);

	/* 2. the login list */
	const ssh_user_auth_entry_t *u = users();
	int n = 0, passwords = 0, ok_names = 1;
	for (; u && u[n].username; n++) {
		if (u[n].type != WOLFSSH_USERAUTH_PUBLICKEY)
			passwords++;
		if (strlen(u[n].username) < 1 || u[n].auth_len < 1)
			ok_names = 0;
	}
	check("login list: exactly the 2 complete public keys", n == 2);
	check("login list: no password entry although a password is set", passwords == 0);
	check("login list: no entry without a name or key", ok_names);
	check("login list: ops then audit",
	      n == 2 && !strcmp(u[0].username, "ops") && !strcmp(u[1].username, "audit"));
	check("login required although ssh_auth is off", server.auth_enabled == true);

	/* 3. later boot: keys exist */
	boot();
	check("later boot: no key generated", made_ed25519 == 0 && made_ecdsa == 0);
	check("later boot: nothing logged as created", !logged("SSH host key created"));
	check("later boot: server starts", server_started);

	/* 4. ecdsa generation fails: ed25519 still made, server still starts */
	wipe_flash();
	fail_ecdsa = 1;
	boot();
	fail_ecdsa = 0;
	check("ecdsa fails: ed25519 still created", flash_file_size("ssh-ed25519.der") == 11);
	check("ecdsa fails: error logged", logged("failed to generate ecdsa key"));
	check("ecdsa fails: server starts with one key", pkeys_loaded == 1 && server_started);

	/* 5. flash write fails for ed25519 */
	wipe_flash();
	fail_write_of = "ssh-ed25519.der";
	boot();
	fail_write_of = NULL;
	check("save fails: error logged, not reported as created",
	      logged("failed to save ed25519 key") && !logged("created: ed25519"));
	check("save fails: ecdsa still created", flash_file_size("ssh-ecdsa.der") == 14);

	/* 6. no public keys: not started, password or not */
	memset(config.ssh_pub_keys, 0, sizeof(config.ssh_pub_keys));
	boot();
	check("no public keys: server not started", !server_started);
	check("no public keys: reason logged", logged("no public keys configured"));

	printf("%s (%d failure%s)\n", failures ? "FAILED" : "all passed",
	       failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
