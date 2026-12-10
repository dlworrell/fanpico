#!/bin/sh
# run_tests.sh - host tests for the CUBIX K80 fault ladder (C13)
# SPDX-License-Identifier: GPL-3.0-or-later
#
# 1. fault_ladder_test: the pure decoder in src/fault_ladder_decode.h
# 2. fault_ladder_sim:  the real src/fault_ladder.c (debounce, latch, clear),
#    compiled from a copy placed beside stubs/ so the stub fanpico.h is used.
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
