#!/bin/sh
# run.sh - C20 certificate test: the real src/tls_cert.c on the real mbedTLS,
# results checked with OpenSSL. Needs PICO_SDK_PATH (for mbedTLS) and
# openssl; skipped without them.
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../../src
MBED=${PICO_SDK_PATH:+$PICO_SDK_PATH/lib/mbedtls}
if [ -z "$MBED" ] || [ ! -f "$MBED/library/x509write_crt.c" ] || ! command -v openssl >/dev/null; then
	echo "tls cert test skipped: needs PICO_SDK_PATH (mbedTLS) and openssl"
	exit 0
fi
CC=${CC:-cc}
w=$(mktemp -d)
trap 'rm -rf "$w"' EXIT
# TLS_TEST_CACHE=<dir> keeps the mbedTLS objects between runs;
# TLS_CERT_SRC=<file> tests another copy of tls_cert.c (mutation checks)
cache=${TLS_TEST_CACHE:-$w}
mkdir -p "$cache"
# Same config route as the firmware: pico_mbedtls_config.h includes
# src/mbedtls_config.h. (Naming mbedtls_config.h directly would pick up
# mbedTLS's own default config from its include directory instead.)
PMB=$PICO_SDK_PATH/src/rp2_common/pico_mbedtls/include
defs="-DNETLINK_PPP=1 -DMBEDTLS_CONFIG_FILE=\"pico_mbedtls_config.h\""
inc="-I$here/stubs -I$src -I$PMB -I$MBED/include -I$MBED/library"
objs=""
for f in "$MBED"/library/*.c; do
	o=$cache/$(basename "$f" .c).o
	[ -f "$o" ] || $CC -O1 -w $defs $inc -c "$f" -o "$o"
	objs="$objs $o"
done
# compile a copy beside the stubs, so its "fanpico.h" is the stub
cp "${TLS_CERT_SRC:-$src/tls_cert.c}" "$w/tls_cert.c"
cp "$here/stubs/fanpico.h" "$here/stubs/util_rp2.h" "$w/"
$CC -O1 -Wall -Wextra -Werror $defs -I"$w" -I"$src" -I"$PMB" -I"$MBED/include" -I"$MBED/library" \
	-c "$w/tls_cert.c" -o "$w/tls_cert.o"
$CC -O1 -Wall -Wextra -Werror $defs $inc -c "$here/tls_cert_test.c" -o "$w/test.o"
$CC -o "$w/t" "$w/test.o" "$w/tls_cert.o" $objs
T=$w/t
set +e   # from here on every check runs, even after a failure
f=0
check() { if eval "$2"; then echo "ok    $1"; else echo "FAIL  $1"; f=$((f + 1)); fi; }
pem() { tr -d '\0' < "$1"; }   # files are NUL-terminated, as on the device

d=$w/flash; mkdir "$d"
# 1. first boot
out=$($T "$d" first)
check "first boot: key and certificate created" '[ -s "$d/key.pem" ] && [ -s "$d/cert.pem" ] && echo "$out" | grep -q "result=1"'
check "first boot: files stored NUL-terminated (as tls.c expects)" '[ "$(tail -c1 "$d/cert.pem" | od -An -tu1 | tr -d " ")" = 0 ]'
pem "$d/cert.pem" > "$w/c.pem"; pem "$d/key.pem" > "$w/k.pem"
fp=$(openssl x509 -in "$w/c.pem" -noout -fingerprint -sha256 | sed 's/.*=//')
check "first boot: logged fingerprint matches OpenSSL's" 'echo "$out" | grep -q "SHA256 $fp"'
txt=$(openssl x509 -in "$w/c.pem" -noout -text)
check "openssl: ECDSA P-256 key" 'echo "$txt" | grep -q "prime256v1"'
check "openssl: signed with ecdsa-with-SHA256" 'echo "$txt" | grep -q "ecdsa-with-SHA256"'
check "openssl: subject CN=cubix-k80" 'openssl x509 -in "$w/c.pem" -noout -subject | grep -q "CN *= *cubix-k80"'
san=$(openssl x509 -in "$w/c.pem" -noout -ext subjectAltName)
check "openssl: SAN has cubix-k80 and cubix-k80.local" 'echo "$san" | grep -q "DNS:cubix-k80\(,\|$\)" && echo "$san" | grep -q "DNS:cubix-k80.local"'
check "openssl: not a CA; server authentication" 'echo "$txt" | grep -q "CA:FALSE" && echo "$txt" | grep -q "TLS Web Server Authentication"'
check "openssl: self-signed signature verifies" 'openssl verify -CAfile "$w/c.pem" -partial_chain "$w/c.pem" >/dev/null 2>&1'
check "openssl: certificate matches key" '[ "$(openssl x509 -in "$w/c.pem" -noout -pubkey)" = "$(openssl pkey -in "$w/k.pem" -pubout)" ]'
check "tls_check_pair: match" '$T "$d" pair'
openssl s_server -accept 0 -naccept 1 -cert "$w/c.pem" -key "$w/k.pem" -www > "$w/srv.log" 2>&1 &
sp=$!; sleep 1
port=$(grep -o "ACCEPT.*:[0-9]*" "$w/srv.log" | grep -o "[0-9]*$" | head -1)
hs=$(echo | timeout 5 openssl s_client -connect "127.0.0.1:${port:-1}" -servername cubix-k80 -CAfile "$w/c.pem" -verify_return_error 2>&1 || true)
kill $sp 2>/dev/null || true
check "TLS handshake with the generated key and certificate verifies" 'echo "$hs" | grep -q "Verify return code: 0 (ok)"'

# 2. later boot: nothing changes
cp "$d/cert.pem" "$w/c1"; cp "$d/key.pem" "$w/k1"
out=$($T "$d" again)
check "later boot: nothing changed" 'echo "$out" | grep -q "result=0" && cmp -s "$d/cert.pem" "$w/c1" && cmp -s "$d/key.pem" "$w/k1"'

# 3. back to self-signed after SYS:TLS:CERT DELETE: key kept
rm "$d/cert.pem"
out=$($T "$d" recert)
check "cert deleted: new certificate, same key" 'echo "$out" | grep -q "existing key" && cmp -s "$d/key.pem" "$w/k1" && ! cmp -s "$d/cert.pem" "$w/c1"'
check "cert deleted: new certificate matches the key" '$T "$d" pair'

# 4. provider flow: CSR -> CA signs -> installed
$T "$d" csr > "$w/req.pem"
check "CSR: OpenSSL verifies its signature" 'openssl req -in "$w/req.pem" -noout -verify >/dev/null 2>&1'
check "CSR: for the device key" '[ "$(openssl req -in "$w/req.pem" -noout -pubkey)" = "$(pem "$d/key.pem" | openssl pkey -pubout)" ]'
rsan=$(openssl req -in "$w/req.pem" -noout -text | grep "DNS:")
check "CSR: asks for both names" 'echo "$rsan" | grep -q "DNS:cubix-k80\(,\|$\)" && echo "$rsan" | grep -q "DNS:cubix-k80.local"'
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$w/ca.key" -out "$w/ca.pem" -subj "/CN=Test Provider CA" -days 30 2>/dev/null
printf 'subjectAltName=DNS:cubix-k80,DNS:cubix-k80.local\nextendedKeyUsage=serverAuth\n' > "$w/ext"
openssl x509 -req -in "$w/req.pem" -CA "$w/ca.pem" -CAkey "$w/ca.key" -CAcreateserial -days 30 -extfile "$w/ext" -out "$w/issued.pem" 2>/dev/null
{ cat "$w/issued.pem"; printf '\0'; } > "$d/cert.pem"   # as SYS:TLS:CERT stores it
check "provider certificate: matches the device key" '$T "$d" pair'
st=$($T "$d" status)
check "provider certificate: status says issued by a CA" 'echo "$st" | grep -q "Issuer: *CN=Test Provider CA" && echo "$st" | grep -q "issued by a certificate authority" && echo "$st" | grep -q "Matches key: yes"'
out=$($T "$d" again)
{ cat "$w/issued.pem"; printf '\0'; } > "$w/issued.dev"
check "provider certificate: not replaced on the next boot" 'echo "$out" | grep -q "result=0" && cmp -s "$d/cert.pem" "$w/issued.dev"'

# 5. wrong certificate (another key): detected
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout /dev/null -out "$w/other.pem" -subj "/CN=other" -days 30 2>/dev/null
{ cat "$w/other.pem"; printf '\0'; } > "$d/cert.pem"
check "wrong certificate: mismatch detected" '! $T "$d" pair'
check "wrong certificate: status says NO" '$T "$d" status | grep -q "Matches key: NO"'

# 6. certificate without its key: refused, certificate kept
rm "$d/key.pem"; cp "$d/cert.pem" "$w/c2"
out=$($T "$d" orphan)
check "no key: refused, certificate left alone" 'echo "$out" | grep -q "result=-1" && cmp -s "$d/cert.pem" "$w/c2" && [ ! -e "$d/key.pem" ]'

# 7. no hostname: fanpico-<serial>
d2=$w/flash2; mkdir "$d2"
$T "$d2" nohost >/dev/null
check "no hostname: CN=fanpico-<serial>" 'pem "$d2/cert.pem" | openssl x509 -noout -subject | grep -q "CN *= *fanpico-E66118604B123456"'

# 8. two first boots make different keys (randomness works)
d3=$w/flash3; mkdir "$d3"; $T "$d3" first >/dev/null
check "two devices get different keys" '! cmp -s "$d/../flash2/key.pem" "$d3/key.pem"'

[ $f -eq 0 ] && echo "tls cert: all passed" || echo "tls cert: $f failure(s)"
exit $f
