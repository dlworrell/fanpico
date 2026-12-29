#!/bin/sh
# k80_status_test.sh - C07: the status line for the K80 test kit's guard.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# 1. The real src/k80_status.c on simulated time (k80_status_test unit).
# 2. With K80_GUARD=<llm.asm>/scripts/k80/guard.sh: the real guard reads the
#    controller's lines in real time, as kit.sh runs it (fan reader on the
#    port, first OK awaited, then the watch loop with fan_heartbeat_s=5 and a
#    stub nvidia-smi). Three runs side by side, about 35 s:
#      healthy  no trip
#      stall    fan2 stops: the guard trips on the controller's FAULT line
#      silent   the controller hangs: the guard trips on the missing OK
#    Skipped if K80_GUARD is not set.
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=${CUBIX_SRC:-$here/../../src}
CC=${CC:-cc}
w=$(mktemp -d)
pids=""
cleanup() { for p in $pids; do kill "$p" 2>/dev/null || :; done; rm -rf "$w"; }
trap cleanup EXIT

$CC -std=gnu11 -Wall -Wextra -Werror -DK80_STATUS_HOST_TEST -I"$src" \
	-o "$w/k80_status_test" "$here/k80_status_test.c" "$src/k80_status.c"
"$w/k80_status_test" unit

# The same C07 decision drives the Rev B GPIO through the real heartbeat module.
$CC -std=gnu11 -Wall -Wextra -Werror -DK80_STATUS_HOST_TEST -I"$src" \
	-I"$here/stubs_pwm" -o "$w/heartbeat_test" "$here/heartbeat_0400z_test.c" \
	"$src/k80_status.c" "$src/heartbeat_0400z.c"
"$w/heartbeat_test"

# The firmware glue the host test cannot run (fanpico.c, command.c): core0
# sends a line every K80_STATUS_PERIOD_MS, core1 stamps its state, and
# SYS:FAULTS:CLEAR also clears a latched FAULT line. K80 profiles only.
gl=0
grep -A2 '^#if CUBIX_K80_PROFILE' "$src/fanpico.c" | grep -A1 'time_passed(&t_k80_status, K80_STATUS_PERIOD_MS)' | grep -q 'k80_status_send();' \
	&& echo "ok    fanpico.c: core0 sends the status line every K80_STATUS_PERIOD_MS" \
	|| { echo "FAIL  fanpico.c: core0 does not send the status line"; gl=1; }
grep -A1 '^#if CUBIX_K80_PROFILE' "$src/fanpico.c" | grep -q 'state->k80_core1_time = get_absolute_time();' \
	&& echo "ok    fanpico.c: core1 stamps the state it publishes" \
	|| { echo "FAIL  fanpico.c: core1 does not stamp its state"; gl=1; }
grep -A1 '^#if CUBIX_K80_PROFILE' "$src/command.c" | grep -q 'k80_status_request_clear();' \
	&& echo "ok    command.c: SYS:FAULTS:CLEAR clears a latched FAULT line" \
	|| { echo "FAIL  command.c: SYS:FAULTS:CLEAR does not clear the FAULT line"; gl=1; }
grep -Fq 'in.efuse_pending = (s->fault_now & FAULT_LADDER_PENDING) != 0;' "$src/fanpico.c" \
	&& echo "ok    fanpico.c: GP27 pending reaches C07" \
	|| { echo "FAIL  fanpico.c: GP27 pending not delivered to C07"; gl=1; }
grep -Fq 'k80_heartbeat_poll(k80_status_heartbeat_allowed(&k80_st, fanpico_state->fault_now));' "$src/fanpico.c" \
	&& echo "ok    fanpico.c: GP26 uses C07 and newest ladder state" \
	|| { echo "FAIL  fanpico.c: GP26 recipient missing"; gl=1; }
[ $gl -eq 0 ] || exit 1

if [ -z "${K80_GUARD:-}" ] || [ ! -f "$K80_GUARD" ]; then
	echo "k80 guard test skipped: set K80_GUARD to llm.asm's scripts/k80/guard.sh"
	exit 0
fi

HB=5   # GATE.TXT's default
printf '#!/bin/sh\necho "0, 45, 60.00, 0x0000000000000000"\n' > "$w/nvidia-smi"
chmod +x "$w/nvidia-smi"

start() { # scenario
	r=$w/$1
	mkdir -p "$r/run" "$r/res"
	mkfifo "$r/port"
	"$w/k80_status_test" feed "$1" > "$r/port" &
	pids="$pids $!"
	K80_RUN=$r/run K80_CONSOLES=/dev/null sh "$K80_GUARD" fan "$r/port" &
	pids="$pids $!"
}
watch() { # scenario: as kit.sh, wait up to 2 x HB... here 10 s for the first OK
	r=$w/$1
	i=0
	while [ ! -s "$r/run/fan_ok" ] && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
	[ -s "$r/run/fan_ok" ] || { echo "FAIL  $1: no OK line reached the guard"; return; }
	K80_RUN=$r/run K80_CONSOLES=/dev/null K80_NVSMI=$w/nvidia-smi K80_POWEROFF=true \
		sh "$K80_GUARD" watch "$r/res" 90 $HB > /dev/null 2>&1 &
	pids="$pids $!"
}
for s in healthy stall silent; do start $s; done
for s in healthy stall silent; do watch $s; done
sleep 26

fail=0
res() { # name ok
	if [ "$2" = 1 ]; then echo "ok    guard: $1"; else echo "FAIL  guard: $1"; fail=$((fail + 1)); fi
}
t=$w/healthy/res/GUARD-TRIP.TXT
[ ! -e "$t" ] && [ -e "$w/healthy/run/guard_ok" ] && [ ! -s "$w/healthy/run/fan_fault" ] && ok=1 || ok=0
res "healthy controller: OK lines keep the guard running, no trip" $ok
t=$w/stall/res/GUARD-TRIP.TXT
grep -q 'GUARD TRIP: fan controller: FAULT fan2 0 rpm' "$t" 2>/dev/null && ok=1 || ok=0
res "fan2 stops: the guard trips on the controller's FAULT line ($(tail -1 "$t" 2>/dev/null))" $ok
t=$w/silent/res/GUARD-TRIP.TXT
grep -q "GUARD TRIP: no OK line from the fan controller for more than $HB s" "$t" 2>/dev/null && ok=1 || ok=0
res "controller hangs: the guard trips on the missing OK line" $ok
[ $fail -eq 0 ] && echo "k80 guard test: all passed" || echo "k80 guard test: FAILED ($fail)"
exit $fail
