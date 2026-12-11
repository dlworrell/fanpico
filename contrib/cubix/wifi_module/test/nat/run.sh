#!/bin/sh
# run.sh - C21 Wi-Fi module NAT test: RP2350 (real C18 PPP client) <-PPP->
# module (esp-lwip's NAPT and PPP server, the firmware's module_net.c and
# module_core.c) <-Wi-Fi-> a LAN host. Needs PICO_SDK_PATH (upstream lwIP)
# and IDF_PATH (ESP-IDF v5.4, for esp-lwip); skipped otherwise.
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
here=$(cd "$(dirname "$0")" && pwd)
mod=$here/../../main
fork=$here/../../../../..
src=$fork/src
UL=${PICO_SDK_PATH:-}/lib/lwip
EL=${IDF_PATH:-}/components/lwip/lwip
if [ -z "${PICO_SDK_PATH:-}" ] || [ -z "${IDF_PATH:-}" ] || [ ! -f "$UL/src/core/tcp.c" ] || [ ! -f "$EL/src/core/ipv4/ip4_napt.c" ]; then
	echo "module NAT test skipped: needs PICO_SDK_PATH and IDF_PATH (ESP-IDF v5.4)"
	exit 0
fi
CC=${CC:-cc}
w=$(mktemp -d)
trap 'rm -rf "$w"' EXIT
cache=${NAT_TEST_CACHE:-$w}
mkdir -p "$cache/esp" "$cache/rp" "$cache/lan"
arch=$fork/contrib/cubix/netlink_test

build_lwip() { # out-dir lwip-root include-flags sources...
	d=$1; root=$2; inc=$3; shift 3
	objs=""
	for f in "$@"; do
		o=$d/$(echo "$f" | tr '/' '_').o
		[ -f "$o" ] || $CC -O1 -w $inc -I"$root/src/include" -c "$f" -o "$o"
		objs="$objs $o"
	done
	echo "$objs"
}

# module: esp-lwip, natively, with the firmware's options and hook
minc="-I$here/module_inc -I$mod -I$arch ${NAT_TEST_CFLAGS:-}"
mobjs=$(build_lwip "$cache/esp" "$EL" "$minc" "$EL"/src/core/*.c "$EL"/src/core/ipv4/*.c "$EL"/src/netif/ppp/*.c "$EL"/src/netif/ppp/polarssl/*.c)
cp "${MODULE_NET_SRC:-$mod/module_net.c}" "$w/module_net.c"
$CC -O1 -Wall -Wextra -Werror -Wno-unused-parameter $minc -I"$EL/src/include" -c "$w/module_net.c" -o "$w/module_net.o"
$CC -O1 -Wall -Wextra -Werror -D_DEFAULT_SOURCE $minc -c "${MODULE_CORE_SRC:-$mod/module_core.c}" -o "$w/module_core.o"
$CC -O1 -Wall -Wextra -Werror -Wno-unused-function $minc -I"$EL/src/include" -c "$here/module_sim.c" -o "$w/module_sim.o"
$CC -o "$w/module_sim" "$w/module_sim.o" "$w/module_net.o" "$w/module_core.o" $mobjs

# RP2350: upstream lwIP with the firmware's netlink options and PPP client
rdefs="-DNETLINK_HOST_TEST -DNETLINK_LCP_ECHO_S=1 -DNETLINK_PPP=1"
rinc="$rdefs -I$arch -I$src"
robjs=$(build_lwip "$cache/rp" "$UL" "$rinc" "$UL"/src/core/*.c "$UL"/src/core/ipv4/*.c "$UL"/src/netif/ppp/*.c "$UL"/src/netif/ppp/polarssl/*.c)
$CC -O1 -Wall -Wextra -Werror $rinc -I"$UL/src/include" -c "$src/netlink_ppp.c" -o "$w/netlink_ppp.o"
$CC -O1 -Wall -Wextra -Werror -Wno-unused-function $rinc -I"$UL/src/include" -c "$here/rp_sim.c" -o "$w/rp_sim.o"
$CC -o "$w/rp_sim" "$w/rp_sim.o" "$w/netlink_ppp.o" $robjs

# LAN host: upstream lwIP, IPv4/TCP/UDP only
linc="-I$here/lan_inc -I$arch"
lobjs=$(build_lwip "$cache/lan" "$UL" "$linc" "$UL"/src/core/*.c "$UL"/src/core/ipv4/*.c)
$CC -O1 -Wall -Wextra -Werror -Wno-unused-function $linc -I"$UL/src/include" -c "$here/lan_sim.c" -o "$w/lan_sim.o"
$CC -o "$w/lan_sim" "$w/lan_sim.o" $lobjs

$CC -O1 -Wall -Wextra -Werror -o "$w/driver" "$here/driver.c"
timeout 300 "$w/driver" "$w"
