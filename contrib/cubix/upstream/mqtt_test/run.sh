#!/bin/sh
# run.sh - test of the upstream MQTT broker patch (adapted from the C22 test) (real lwIP MQTT + altcp_tls +
# mbedTLS over the real netlink PPP client). Needs PICO_SDK_PATH and openssl.
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
here=$(cd "$(dirname "$0")" && pwd)
FORK=$(cd "$here/../../../.." && pwd); src=$FORK/src
# UPSTREAM_SRC: src/ of an upstream fanpico tree with the patch applied
# (for its mbedtls_config.h). The auth mode is copied into lwipopts.h here.
UPSRC=${UPSTREAM_SRC:-}
if [ -z "$UPSRC" ] || [ ! -f "$UPSRC/mbedtls_config.h" ]; then
	echo "upstream mqtt test skipped: set UPSTREAM_SRC to a patched upstream src/"
	exit 0
fi
SDK=${PICO_SDK_PATH:-}
L=$SDK/lib/lwip; M=$SDK/lib/mbedtls
if [ -z "$SDK" ] || [ ! -f "$L/src/apps/mqtt/mqtt.c" ] || [ ! -f "$M/library/ssl_tls.c" ] || ! command -v openssl >/dev/null; then
	echo "mqtt tls test skipped: needs PICO_SDK_PATH (lwIP, mbedTLS) and openssl"
	exit 0
fi
CC=${CC:-cc}
w=$(mktemp -d)
trap 'rm -rf "$w"' EXIT
cache=${MQTT_TEST_CACHE:-$w}
mkdir -p "$cache"
# Same mbedTLS config route as the firmware (see tls_test/run.sh)
defs="-DNETLINK_HOST_TEST -DNETLINK_LCP_ECHO_S=1 -DNETLINK_PPP=1 -DMBEDTLS_CONFIG_FILE=\"pico_mbedtls_config.h\" ${MQTT_TEST_CFLAGS:-}"
inc="-I$here -I$UPSRC -I$FORK/contrib/cubix/netlink_test -I$src -I$SDK/src/rp2_common/pico_mbedtls/include -I$L/src/include -I$M/include"
objs=""
for f in "$L"/src/core/*.c "$L"/src/core/ipv4/*.c "$L"/src/netif/ppp/*.c "$L"/src/netif/ppp/polarssl/*.c \
         "$L"/src/apps/altcp_tls/altcp_tls_mbedtls_mem.c \
         "$SDK"/src/rp2_common/pico_lwip/altcp_tls_mbedtls.c \
         "$L"/src/apps/mqtt/mqtt.c "$L"/src/api/err.c "$M"/library/*.c; do
	o=$cache/$(echo "$f" | tr '/' '_').o
	# the SDK's patched altcp_tls_mbedtls.c (built by the firmware) needs
	# lwIP's altcp_tls directory for its private headers
	[ -f "$o" ] || $CC -O1 -w $defs $inc -I"$M/library" -I"$L/src/apps/altcp_tls" -c "$f" -o "$o"
	objs="$objs $o"
done
$CC -O1 -Wall -Wextra -Werror $defs $inc -c "$src/netlink_ppp.c" -o "$w/netlink_ppp.o"
$CC -O1 -Wall -Wextra -Werror $defs $inc -c "$here/mqtt_tls_test.c" -o "$w/test.o"
$CC -o "$w/t" "$w/test.o" "$w/netlink_ppp.o" $objs

# certificates: trusted CA, another CA, servers
c=$w/certs; mkdir "$c"
mk_ca() { openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$c/$1.key" -out "$c/$1.pem" -subj "/CN=$2" -days 30 2>/dev/null; }
mk_srv() { # idx name ca
	openssl req -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$c/srv$1.key" -out "$c/srv$1.csr" -subj "/CN=$2" 2>/dev/null
	printf 'subjectAltName=DNS:%s\nextendedKeyUsage=serverAuth\n' "$2" > "$c/ext$1"
	openssl x509 -req -in "$c/srv$1.csr" -CA "$c/$3.pem" -CAkey "$c/$3.key" -CAcreateserial -days 30 -extfile "$c/ext$1" -out "$c/srv$1.crt" 2>/dev/null
}
mk_ca ca "Trusted Broker CA"
mk_ca other "Some Other CA"
mk_srv 1 broker.test ca
mk_srv 2 broker.test other
mk_srv 3 other.test ca
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$c/srv4.key" -out "$c/srv4.crt" -subj "/CN=broker.test" -addext "subjectAltName=DNS:broker.test" -days 30 2>/dev/null
echo "--- with SYS:MQTT:CA"
timeout 180 "$w/t" "$c" || exit 1
echo "--- without a CA (unchanged behaviour, unverified)"
timeout 180 "$w/t" "$c" noca
