#!/bin/sh
# policy_check.sh - check a built 0400Z_K80 firmware against the C19 network policy
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: policy_check.sh <build-dir>/fanpico.elf
# Looks at the linked symbols: code that must not be in the image (plain
# HTTP start-up, Telnet, SNMP) and code that must be (HTTPS start-up, SSH
# host-key creation, the netlink lwIP lock). Needs arm-none-eabi-nm.
set -e
elf=$1
[ -f "$elf" ] || { echo "usage: $0 fanpico.elf"; exit 2; }
NM=${NM:-arm-none-eabi-nm}
syms=$(mktemp)
trap 'rm -f "$syms"' EXIT
$NM "$elf" | awk '{print $NF}' | sort -u > "$syms"
fail=0
for s in httpd_init telnet_server_init telnet_server_start telnetserver_init \
         cmd_telnet_server cmd_telnet_auth snmp_init fanpico_snmp_init; do
	if grep -qx "$s" "$syms"; then
		echo "FAIL  $s is in the image"; fail=$((fail + 1))
	else
		echo "ok    $s absent"
	fi
done
for s in httpd_inits ssh_ensure_host_keys tls_ensure_server_cert tls_check_pair tls_check_ca_pem \
         tls_renew_server_config tls_renew_poll \
         netlink_lwip_lock netlink_init; do
	if grep -qx "$s" "$syms"; then
		echo "ok    $s present"
	else
		echo "FAIL  $s missing"; fail=$((fail + 1))
	fi
done
[ $fail -eq 0 ] && echo "policy: all passed" || echo "policy: $fail failure(s)"
exit $fail
