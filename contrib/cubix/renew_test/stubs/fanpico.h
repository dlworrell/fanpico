/* Stub fanpico.h for the C23 renewal test: what src/tls_renew.c uses */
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
void log_msg(int priority, const char *format, ...);
int flash_read_file(char **bufptr, uint32_t *sizeptr, const char *filename);
int flash_write_file(const char *buf, uint32_t size, const char *filename);
struct altcp_tls_config *tls_server_config(void);
/* tls_renew.c (C23) */
struct altcp_tls_config *tls_renew_server_config(void);
void tls_renew_init(void);
void tls_renew_poll(void);
void tls_renew_now(void);
void tls_renew_get(unsigned *renewals, unsigned *failures, const char **serial);
void tls_renew_get_c24(unsigned *by_token, unsigned *saves, const char **last_err);
char *tls_renew_token(void);
int tls_renew_install_chain(const char *pem);
int tls_renew_handle_response(const char *resp, size_t len);
int tls_renew_print_status(void);
#endif
