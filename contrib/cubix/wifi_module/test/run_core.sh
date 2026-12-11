#!/bin/sh
# run_core.sh - C21 module_core.c unit test (plain C, no SDKs needed)
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
here=$(cd "$(dirname "$0")" && pwd)
w=$(mktemp -d)
trap 'rm -rf "$w"' EXIT
${CC:-cc} -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -I"$here/../main" \
	"${MODULE_CORE_SRC:-$here/../main/module_core.c}" "$here/core_test.c" -o "$w/t"
"$w/t"
