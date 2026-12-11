#!/bin/sh
# run.sh - C23 certificate renewal test against a real step-ca.
# Needs PICO_SDK_PATH, openssl, and the step and step-ca binaries
# (STEP_BIN_DIR, or on PATH). Skipped if any is missing.
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../../src
libs=$here/../../../libs
SDK=${PICO_SDK_PATH:-}
L=$SDK/lib/lwip; M=$SDK/lib/mbedtls
STEP=${STEP_BIN_DIR:+$STEP_BIN_DIR/}step
STEPCA=${STEP_BIN_DIR:+$STEP_BIN_DIR/}step-ca
if [ -z "$SDK" ] || [ ! -f "$L/src/core/tcp.c" ] || [ ! -f "$M/library/ssl_tls.c" ] \
   || ! command -v openssl >/dev/null || ! command -v "$STEP" >/dev/null || ! command -v "$STEPCA" >/dev/null; then
	echo "renewal test skipped: needs PICO_SDK_PATH, openssl, step and step-ca"
	exit 0
fi
CC=${CC:-cc}
w=$(mktemp -d)
capid=
cleanup() { [ -n "$capid" ] && kill "$capid" 2>/dev/null; rm -rf "$w"; }
trap cleanup EXIT
cache=${RENEW_TEST_CACHE:-$w}
mkdir -p "$cache"

# ---- build: same mbedTLS config route as the firmware ----
defs="-DNETLINK_HOST_TEST -DNETLINK_LCP_ECHO_S=1 -DNETLINK_PPP=1 -DTLS_RENEW_FIRST_DELAY_S=5 -DMBEDTLS_CONFIG_FILE=\"pico_mbedtls_config.h\" ${RENEW_TEST_CFLAGS:-}"
inc="-I$here -I$here/stubs -I$here/../netlink_test -I$src -I$SDK/src/rp2_common/pico_mbedtls/include -I$L/src/include -I$M/include -I$libs/cJSON"
objs=""
for f in "$L"/src/core/*.c "$L"/src/core/ipv4/*.c "$L"/src/netif/ppp/*.c "$L"/src/netif/ppp/polarssl/*.c \
         "$L"/src/apps/altcp_tls/altcp_tls_mbedtls_mem.c \
         "$SDK"/src/rp2_common/pico_lwip/altcp_tls_mbedtls.c \
         "$L"/src/api/err.c "$M"/library/*.c "$libs"/cJSON/cJSON.c; do
	o=$cache/$(echo "$f" | tr '/' '_').o
	[ -f "$o" ] || $CC -O1 -w $defs $inc -I"$M/library" -I"$L/src/apps/altcp_tls" -c "$f" -o "$o"
	objs="$objs $o"
done
# compile tls_renew.c beside the stubs, so its "fanpico.h" is the stub
cp "${TLS_RENEW_SRC:-$src/tls_renew.c}" "$w/tls_renew.c"
cp "$here/stubs/fanpico.h" "$w/"
$CC -O1 -Wall -Wextra -Werror $defs -I"$w" $inc -c "$w/tls_renew.c" -o "$w/tls_renew.o"
$CC -O1 -Wall -Wextra -Werror $defs $inc -c "$src/netlink_ppp.c" -o "$w/netlink_ppp.o"
$CC -O1 -Wall -Wextra -Werror -Wno-unused-parameter $defs $inc -c "$here/renew_test.c" -o "$w/test.o"
$CC -o "$w/t" "$w/test.o" "$w/tls_renew.o" "$w/netlink_ppp.o" $objs

# ---- a throwaway step-ca: certificates of 3 minutes ----
export STEPPATH="$w/step" NO_PROXY=127.0.0.1,localhost no_proxy=127.0.0.1,localhost
port=$((19000 + $$ % 1000))
printf 'renew-test-only\n' > "$w/pw"
"$STEP" ca init --deployment-type standalone --name "Renew Test CA" --dns 10.42.0.1 \
	--dns 127.0.0.1 --address "127.0.0.1:$port" --provisioner test \
	--password-file "$w/pw" --provisioner-password-file "$w/pw" > "$w/init.log" 2>&1
python3 - "$STEPPATH" "$port" <<'EOF'
import json, sys
p = sys.argv[1] + '/config/ca.json'; c = json.load(open(p))
c['authority']['claims'] = {"minTLSCertDuration": "1m", "defaultTLSCertDuration": "3m",
                            "maxTLSCertDuration": "24h"}
json.dump(c, open(p, 'w'), indent=2)
p = sys.argv[1] + '/config/defaults.json'; d = json.load(open(p))
d['ca-url'] = 'https://127.0.0.1:' + sys.argv[2]; json.dump(d, open(p, 'w'), indent=2)
EOF
"$STEPCA" --password-file "$w/pw" "$STEPPATH/config/ca.json" > "$w/ca.log" 2>&1 &
capid=$!
i=0
until curl -s --cacert "$STEPPATH/certs/root_ca.crt" "https://127.0.0.1:$port/health" | grep -q ok; do
	i=$((i + 1)); [ $i -gt 60 ] && { echo "step-ca did not start"; cat "$w/ca.log"; exit 1; }
	sleep 0.5
done

# ---- controller flash: key, enrollment certificate, root, server ----
fl=$w/flash; u=$w/unit; mkdir "$fl" "$u"
sign() { # csr out [not-after]
	"$STEP" ca sign "$1" "$2" --provisioner test --provisioner-password-file "$w/pw" --not-after "${3:-3m}" > /dev/null 2>&1
}
openssl ecparam -name prime256v1 -genkey -noout -out "$fl/key.pem" 2>/dev/null
openssl req -new -key "$fl/key.pem" -subj /CN=cubix-k80 -addext "subjectAltName=DNS:cubix-k80" -out "$w/dev.csr" 2>/dev/null
sign "$w/dev.csr" "$fl/cert.pem"
# RENEW_TEST_LEAF_ONLY=1: flash holds only the leaf (diagnostic: renewal
# still works, but until the first renewal the chain is incomplete)
if [ -n "${RENEW_TEST_LEAF_ONLY:-}" ]; then
	awk '/BEGIN/{n++} n==1' "$fl/cert.pem" > "$w/leaf.pem" && mv "$w/leaf.pem" "$fl/cert.pem"
fi
cp "$STEPPATH/certs/root_ca.crt" "$fl/stepca-root.pem"
printf '10.42.0.1:9443' > "$fl/stepca.cfg"
# unit-test material: a step-ca certificate for another key, and our key
# signed by an unrelated CA
openssl ecparam -name prime256v1 -genkey -noout -out "$u/other.key" 2>/dev/null
openssl req -new -key "$u/other.key" -subj /CN=cubix-k80 -out "$u/other.csr" 2>/dev/null
sign "$u/other.csr" "$u/otherkey.crt"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$u/fake.key" -out "$u/fakeroot.crt" -subj "/CN=Fake CA" -days 1 2>/dev/null
openssl x509 -req -in "$w/dev.csr" -CA "$u/fakeroot.crt" -CAkey "$u/fake.key" -CAcreateserial -days 1 -out "$u/fakeca.crt" 2>/dev/null
openssl x509 -in "$fl/cert.pem" -noout -serial -dates | sed 's/^/    enrollment certificate: /'

timeout 600 "$w/t" "$fl" "$u" "$port"
