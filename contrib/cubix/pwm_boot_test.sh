#!/bin/sh
# pwm_boot_test.sh - C06: the real src/pwm.c on a model of the RP2350's GPIO
# and PWM hardware, for both K80 profiles and one stock profile, plus a
# source check of the two C06 lines in fanpico.c that the model cannot run.
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=${CUBIX_SRC:-$here/../../src}
CC=${CC:-cc}
w=$(mktemp -d)
trap 'rm -rf "$w"' EXIT

run() { # board mode
	d=$w/$1
	mkdir -p "$d"
	cp -R "$here/stubs_pwm/." "$d/"
	printf '#include "boards/%s.h"\n#define FANPICO_BOARD "%s"\n' "$1" "$1" > "$d/config.h"
	cp "$src/pwm.c" "$d/pwm.c"
	$CC -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-sign-compare -Wno-type-limits \
		-I"$d" -I"$src" -o "$d/sim" "$here/pwm_boot_sim.c" "$d/pwm.c" -lm
	"$d/sim" "$2"
}
run 0400Z_K80 k80
run 0804D_K80 k80
run 0804D stock

# fanpico.c: setup() calls boot_pwm_outputs(), and clear_state() starts the
# reported fan duty at FAN_BOOT_DUTY, both only in the K80 profiles
f=$src/fanpico.c
fail=0
awk '/^static void setup\(\)/,/^}/' "$f" | grep -A1 '^#if CUBIX_K80_PROFILE' | grep -q 'boot_pwm_outputs();' \
	&& echo "ok    fanpico.c: setup() uses boot_pwm_outputs() in the K80 profiles" \
	|| { echo "FAIL  fanpico.c: setup() does not call boot_pwm_outputs()"; fail=1; }
awk '/^static void clear_state/,/^}/' "$f" | grep -A3 '^#if CUBIX_K80_PROFILE' > "$w/cs"
grep -q 'fan_duty\[i\] = FAN_BOOT_DUTY;' "$w/cs" && grep -q 'fan_duty_prev\[i\] = FAN_BOOT_DUTY;' "$w/cs" \
	&& echo "ok    fanpico.c: clear_state() starts fan_duty and fan_duty_prev at FAN_BOOT_DUTY" \
	|| { echo "FAIL  fanpico.c: clear_state() does not start the fan duty at FAN_BOOT_DUTY"; fail=1; }
exit $fail
