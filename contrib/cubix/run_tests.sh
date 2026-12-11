#!/bin/sh
# run_tests.sh - host tests for the CUBIX K80 fault ladder (C13)
# SPDX-License-Identifier: GPL-3.0-or-later
#
# 1. fault_ladder_test: the pure decoder in src/fault_ladder_decode.h
# 2. fault_ladder_sim:  the real src/fault_ladder.c (debounce, latch, clear),
#    compiled from a copy placed beside stubs/ so the stub fanpico.h is used.
# 3. pinmap_check:      the 0400Z_K80 pin map against RP2350-Zero and firmware rules.
# 4. onewire_sim:       the real src/onewire_multi.c (one bus per card) on
#    four simulated buses, compiled beside stubs_onewire/.
# 5. efuse_budget.py:   eFuse fault budget (skipped if python3 is missing).
# 6. netlink_test:      the real src/netlink_ppp.c against an independent lwIP
#    PPP server over a socketpair (needs lwIP: LWIP_DIR or PICO_SDK_PATH,
#    skipped otherwise; takes about a minute).
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src
CC=${CC:-cc}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

$CC -std=c99 -Wall -Wextra -Werror -I"$src" -o "$work/fault_ladder_test" "$here/fault_ladder_test.c"
"$work/fault_ladder_test"

cp -R "$here/stubs/." "$work/"
cp "$src/fault_ladder.c" "$work/fault_ladder.c"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$work" -I"$src" -o "$work/fault_ladder_sim" \
	"$here/fault_ladder_sim.c" "$work/fault_ladder.c"
"$work/fault_ladder_sim" "$@"

$CC -std=c99 -Wall -Wextra -Werror -I"$src" -o "$work/pinmap_check" "$here/pinmap_check.c"
"$work/pinmap_check"

ow=$work/onewire
mkdir -p "$ow"
cp -R "$here/stubs_onewire/." "$ow/"
cp "$src/onewire_multi.c" "$ow/onewire_multi.c"
$CC -std=gnu11 -Wall -Wextra -Werror -I"$ow" -o "$ow/onewire_sim" \
	"$here/onewire_sim.c" "$ow/onewire_multi.c"
"$ow/onewire_sim" "$@"

if command -v python3 >/dev/null 2>&1; then
	python3 "$here/efuse_budget.py"
else
	echo "efuse_budget.py skipped: python3 not found"
fi

"$here/netlink_test/build.sh"
