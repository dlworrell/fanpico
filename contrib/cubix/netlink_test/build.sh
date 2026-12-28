#!/bin/sh
# build.sh - build and run the C18 netlink host test.
# SPDX-License-Identifier: GPL-3.0-or-later
# Needs lwIP: set LWIP_DIR, or PICO_SDK_PATH with lib/lwip checked out.
# Optional: NETLINK_TEST_OUT=<dir> keeps the build there, NETLINK_TEST_NORUN=1
# builds without running, NETLINK_TEST_CFLAGS adds flags (for example
# "-DLWIP_DEBUG -DPPP_DEBUG=0x80" for PPP traces).
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../../src
LWIP_DIR=${LWIP_DIR:-${PICO_SDK_PATH:+$PICO_SDK_PATH/lib/lwip}}
if [ -z "$LWIP_DIR" ] || [ ! -f "$LWIP_DIR/src/core/init.c" ]; then
	echo "netlink test skipped: lwIP not found (set LWIP_DIR or PICO_SDK_PATH)"
	exit 0
fi
CC=${CC:-cc}
if [ -n "$NETLINK_TEST_OUT" ]; then
	work=$NETLINK_TEST_OUT; mkdir -p "$work"
else
	work=$(mktemp -d)
	trap 'rm -rf "$work"' EXIT
fi
inc="-I$here -I$src -I$LWIP_DIR/src/include"
defs="-DNETLINK_HOST_TEST -DNETLINK_LCP_ECHO_S=1 ${NETLINK_TEST_CFLAGS:-}"
objs=""
for f in "$LWIP_DIR"/src/core/*.c "$LWIP_DIR"/src/core/ipv4/*.c \
         "$LWIP_DIR"/src/netif/ppp/*.c "$LWIP_DIR"/src/netif/ppp/polarssl/*.c; do
	o=$work/$(echo "$f" | tr '/' '_').o
	$CC -std=gnu11 -O1 -w $defs $inc -c "$f" -o "$o"
	objs="$objs $o"
done
$CC -std=gnu11 -O1 -Wall -Wextra -Werror $defs $inc -c "$src/netlink_ppp.c" -o "$work/netlink_ppp.o"
$CC -std=gnu11 -O1 -Wall -Wextra -Werror $defs $inc -c "$here/netlink_host.c" -o "$work/netlink_host.o"
$CC -o "$work/netlink_host" "$work/netlink_host.o" "$work/netlink_ppp.o" $objs
[ -n "$NETLINK_TEST_NORUN" ] || "$work/netlink_host"
