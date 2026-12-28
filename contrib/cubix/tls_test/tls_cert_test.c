/* tls_cert_test.c - host test of src/tls_cert.c (CUBIX K80, C20)

   SPDX-License-Identifier: GPL-3.0-or-later

   Runs the real tls_cert.c on the real mbedTLS (the SDK's copy, built with
   the firmware's src/mbedtls_config.h). Flash is a directory: each flash
   file is a file there, so run.sh can check the results with OpenSSL.

   Usage: tls_cert_test <dir> <step>
     first      first boot: creates key.pem + cert.pem
     again      later boot: must change nothing
     recert     cert.pem deleted beforehand: new cert, same key
     orphan     key.pem deleted beforehand: must refuse, keep cert.pem
     nohost     no hostname set: name must be fanpico-<serial>
     csr        print a CSR for key.pem to stdout
     pair       exit 0 if cert.pem matches key.pem
     status     print SYS:TLS:STATUS? output
*/

#include <stdarg.h>
#include <sys/stat.h>
#include "fanpico.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/platform_time.h"

static struct fanpico_config config = { "cubix-k80" };
const struct fanpico_config *cfg = &config;
static const char *dir;
static char logbuf[4096];

void log_msg(int priority, const char *format, ...)
{
	va_list ap;
	(void)priority;
	va_start(ap, format);
	vsnprintf(logbuf + strlen(logbuf), sizeof(logbuf) - strlen(logbuf), format, ap);
	va_end(ap);
	strcat(logbuf, "\n");
}
const char *pico_serial_str() { return "E66118604B123456"; }

static void path(char *p, size_t n, const char *f) { snprintf(p, n, "%s/%s", dir, f); }
int flash_file_size(const char *f)
{
	char p[512]; struct stat st;
	path(p, sizeof(p), f);
	return stat(p, &st) ? -2 : (int)st.st_size;
}
int flash_read_file(char **buf, uint32_t *size, const char *f)
{
	char p[512]; FILE *fp; long n;
	path(p, sizeof(p), f);
	if (!(fp = fopen(p, "rb")))
		return -2;
	fseek(fp, 0, SEEK_END); n = ftell(fp); rewind(fp);
	*buf = malloc(n);
	*size = fread(*buf, 1, n, fp);
	fclose(fp);
	return 0;
}
int flash_write_file(const char *buf, uint32_t size, const char *f)
{
	char p[512]; FILE *fp;
	path(p, sizeof(p), f);
	if (!(fp = fopen(p, "wb")))
		return -5;
	fwrite(buf, 1, size, fp);
	fclose(fp);
	return 0;
}

/* mbedTLS hooks the firmware gets from the Pico SDK */
int mbedtls_hardware_poll(void *data, unsigned char *out, size_t len, size_t *olen)
{
	FILE *fp = fopen("/dev/urandom", "rb");
	(void)data;
	*olen = fp ? fread(out, 1, len, fp) : 0;
	if (fp) fclose(fp);
	return *olen == len ? 0 : -1;
}
/* MBEDTLS_PLATFORM_MS_TIME_ALT (firmware config): the SDK supplies this */
mbedtls_ms_time_t mbedtls_ms_time(void) { return 0; }

int main(int argc, char **argv)
{
	int res;

	if (argc < 3)
		return 2;
	dir = argv[1];
	const char *step = argv[2];

	if (!strcmp(step, "csr"))
		return tls_print_csr() ? 1 : 0;
	if (!strcmp(step, "pair"))
		return tls_check_pair() ? 1 : 0;
	if (!strcmp(step, "status"))
		return tls_print_status() ? 1 : 0;
	if (!strcmp(step, "nohost"))
		config.hostname[0] = 0;

	res = tls_ensure_server_cert();
	printf("result=%d\n%s", res, logbuf);
	return 0;
}
