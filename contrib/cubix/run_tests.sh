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
# 7. sshd_sim:          the real src/sshd.c and src/ssh_util.c (netlink build):
#    host keys made on first boot, public-key login only, compiled beside
#    stubs_sshd/.
# 8. tls_test:          the real src/tls_cert.c on the real mbedTLS: first-boot
#    self-signed certificate, CSR, provider certificate, checked with
#    OpenSSL (needs PICO_SDK_PATH and openssl, skipped otherwise).
# 9. mqtt_tls_test:     the real lwIP MQTT client and TLS layer over the real
#    PPP client, against four test brokers: only the one with the trusted CA
#    and the right name gets the connection (and the password).
# 10. renew_test:       the real src/tls_renew.c renews the HTTPS certificate
#    from a real step-ca over the PPP link; new connections get each new
#    certificate, an open session survives; C24: renewals are saved to
#    flash and served after a reboot, and an expired certificate is renewed
#    with a token when step-ca allows it (needs step and step-ca, skipped
#    otherwise).
# 11. wifi_module core:  the Wi-Fi module's allow-list, forwards and console
#    parser (C21).
# 12. wifi_module NAT:   the module's real network code on esp-lwip, between
#    the RP2350's real PPP client and a LAN host: forwards only from the
#    allow-list with the client's address kept, NAT out, no direct route
#    to the RP2350, recovery after restarts (needs IDF_PATH for esp-lwip,
#    skipped otherwise).
# 13. pwm_boot_test:    C06: the real src/pwm.c on a model of the RP2350's
#    GPIO and PWM hardware: in the K80 profiles no fan output drops below
#    100% from reset to the first update_outputs().
# 14. k80_status_test:  C07: the status line for the K80 test kit's guard,
#    on simulated time; with K80_GUARD=<llm.asm>/scripts/k80/guard.sh also
#    against the real guard in real time (about 35 s; skipped otherwise).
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
# again with the Cubix 12 V sense resistor of 0400Z_K80 rev B
$CC -std=gnu99 -Wall -Wextra -Werror -DFAULT_LADDER_R_SENSE=10000.0f -I"$work" -I"$src" \
	-o "$work/fault_ladder_sim_sense" "$here/fault_ladder_sim.c" "$work/fault_ladder.c"
"$work/fault_ladder_sim_sense" "$@"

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

sd=$work/sshd
mkdir -p "$sd"
cp -R "$here/stubs_sshd/." "$sd/"
cp "$src/sshd.c" "$src/ssh_util.c" "$sd/"
# -Wno-format/-Wno-sign-compare: upstream code written for ARM, where uint32_t
# is unsigned long
$CC -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-format -Wno-sign-compare \
	-DNETLINK_PPP=1 -DNO_RSA -DNDEBUG \
	-I"$sd" -o "$sd/sshd_sim" "$here/sshd_sim.c" "$sd/sshd.c" "$sd/ssh_util.c"
"$sd/sshd_sim"

"$here/netlink_test/build.sh"

"$here/tls_test/run.sh"

"$here/mqtt_tls_test/run.sh"

"$here/renew_test/run.sh"

"$here/wifi_module/test/run_core.sh"

"$here/wifi_module/test/nat/run.sh"

"$here/pwm_boot_test.sh"

"$here/k80_status_test.sh"
