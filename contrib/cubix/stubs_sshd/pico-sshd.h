/* Stub pico-sshd.h for sshd_sim: the server struct fields sshd.c sets */
#ifndef PICO_SSHD_H
#define PICO_SSHD_H 1
#include <stdint.h>
#include <stdbool.h>
#include "wolfssh/ssh.h"
#include "fanpico.h"

#define MAX_LOGIN_LENGTH 32
typedef enum { CS_NONE = 0, CS_ACCEPT, CS_CONNECT } ssh_connection_state_t;

typedef struct ssh_server_t {
	ssh_connection_state_t cstate;
	char login[MAX_LOGIN_LENGTH + 1];
	uint16_t port;
	const char *banner;
	bool auth_enabled;
	uint8_t max_auth_tries;
	void *auth_cb_ctx;
	void (*log_cb)(int priority, const char *format, ...);
	int (*allow_connect_cb)(ip_addr_t *src_ip);
} ssh_server_t;

typedef struct ssh_user_auth_entry_t {
	int type;
	const char *username;
	const uint8_t *auth;
	uint32_t auth_len;
} ssh_user_auth_entry_t;

typedef int err_t;
ssh_server_t* ssh_server_new(size_t rxbuf_size, size_t txbuf_size);
bool ssh_server_start(ssh_server_t *st, bool stdio);
bool ssh_server_client_connected(ssh_server_t *st);
err_t ssh_server_get_client_ip(const ssh_server_t *st, ip_addr_t *ip, uint16_t *port);
err_t ssh_server_disconnect_client(ssh_server_t *st);
const char *ssh_server_get_pubkey_hash(const void *pkey, uint32_t pkey_len, char *str_buf, uint32_t str_buf_len);
int ssh_server_add_priv_key(ssh_server_t *st, int type, const uint8_t *key, uint32_t key_len);
const char *ssh_server_connection_state_name(ssh_connection_state_t state);
#endif
