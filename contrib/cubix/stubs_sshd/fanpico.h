/* Stub fanpico.h for sshd_sim (CUBIX K80, C19): only what src/sshd.c and
   src/ssh_util.c use, with the same names and types as the real header. */
#ifndef FANPICO_H
#define FANPICO_H 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#define LOG_ERR     3
#define LOG_WARNING 4
#define LOG_NOTICE  5
#define LOG_INFO    6
#define LOG_DEBUG   7
void log_msg(int priority, const char *format, ...);

typedef struct { uint32_t addr; } ip_addr_t;
typedef struct acl_entry_t {
	ip_addr_t ip;
	uint8_t prefix;
} acl_entry_t;

#define SSH_MAX_ACL_ENTRIES 4
#define SSH_MAX_PUB_KEYS    4
#define MAX_USERNAME_LEN    16
#define MAX_PWHASH_LEN      128

struct ssh_public_key {
	char username[MAX_USERNAME_LEN + 1];
	char type[32 + 1];
	char name[32 + 1];
	uint8_t pubkey[128];
	uint16_t pubkey_size;
};

struct fanpico_config {
	bool ssh_auth;
	uint16_t ssh_port;
	char ssh_user[MAX_USERNAME_LEN + 1];
	char ssh_pwhash[MAX_PWHASH_LEN + 1];
	struct ssh_public_key ssh_pub_keys[SSH_MAX_PUB_KEYS];
	acl_entry_t ssh_acls[SSH_MAX_ACL_ENTRIES];
};
extern const struct fanpico_config *cfg;

int flash_read_file(char **bufptr, uint32_t *sizeptr, const char *filename);
int flash_write_file(const char *buf, uint32_t size, const char *filename);
int flash_delete_file(const char *filename);
int flash_file_size(const char *filename);
char *base64encode_raw(const void *input, size_t input_len);
int base64decode_raw(const void *input, size_t input_len, void **output);
char *strncopy(char *dst, const char *src, size_t size);

void ssh_list_pkeys();
int ssh_create_pkey(const char* args);
int ssh_delete_pkey(const char* args);
int ssh_get_pkey(int index, char** buf_ptr, uint32_t* buf_size_ptr, const char** name_ptr);
int ssh_ensure_host_keys(void);
int str_to_ssh_pubkey(const char *s, struct ssh_public_key *pk);
const char* ssh_pubkey_to_str(const struct ssh_public_key *pk, char *s, size_t s_len);
void sshserver_init();
#endif
