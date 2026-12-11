/* Stub fanpico.h for the C20 certificate test: what src/tls_cert.c uses */
#ifndef FANPICO_H
#define FANPICO_H 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#define LOG_ERR    3
#define LOG_NOTICE 5
void log_msg(int priority, const char *format, ...);
struct fanpico_config { char hostname[32]; };
extern const struct fanpico_config *cfg;
int flash_read_file(char **bufptr, uint32_t *sizeptr, const char *filename);
int flash_write_file(const char *buf, uint32_t size, const char *filename);
int flash_file_size(const char *filename);
int tls_ensure_server_cert(void);
int tls_check_pair(void);
int tls_print_csr(void);
int tls_print_status(void);
#endif
