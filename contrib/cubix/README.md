# CUBIX four-K80 cooling controller (drafts)

Work in progress for a Fanpico-based fan controller cooling four passive
Tesla K80 cards in a Cubix Xpander. **Nothing here has been flashed or
built into hardware.** The controller board's KiCad files are in
[`boards/fanpico-0400Z_K80/`](../../boards/fanpico-0400Z_K80/). The design is on hold for the release gates in the
project's electrical fault review; an independent power cutoff (SAFE-01)
is still required.

## Unified publication

See the [unified build plans, PCBWay files, firmware, BOMs and CAD renderings](UNIFIED_BUILD.md).
GP26 is integrated in the prototype firmware; no safety qualification is claimed. See the [current Rev B heartbeat and fault review](docs/REV-B-GP26-RECONCILIATION.md). The iteration notes and earlier BOM revisions are historical, not the current build instructions.

## Board profiles

| Profile | Board | Build |
|---|---|---|
| `0400Z_K80` (current) | 4-fan carrier on a Waveshare RP2350-Zero, header pins only | `-DPICO_BOARD=waveshare_rp2350_zero -DFANPICO_BOARD=0400Z_K80` |
| `0804D_K80` (earlier) | 0804D layout on a Pico 2 | `-DPICO_BOARD=pico2 -DFANPICO_BOARD=0804D_K80` |

## Iterations in this branch

| Step | What | Where |
|---|---|---|
| C03 | `0804D_K80` profile: LCD and 1-Wire probes together; stale probes report the default temperature | `src/boards/0804D_K80.*`, `src/sensors.c` |
| C13 | eFuse fault ladder on GP27: debounced, latched, `SYS:FAULTS?` / `SYS:FAULTS:CLEAR` | `src/fault_ladder*`, `src/command.c` |
| C14 | `0400Z_K80` profile for the RP2350-Zero | `src/boards/0400Z_K80.*` |
| C15 | Rev 5 parts list and the probe plan (one 1-Wire bus per card) | `bom/`, `docs/` |
| C16 | One 1-Wire bus per card on GP12-GP15: fixed slots, faults stay on their bus, `SYS:ONEWIRE:BUSES?` | `src/onewire_multi.c`, `docs/` |
| C17 | Rev 6: floating external 12 V supply instead of a USB isolator, input eFuse at about 7 A, eFuse fault budget | `efuse_budget.py`, `bom/`, `docs/` |
| C18 | PPP link to an external Wi-Fi module on UART0 (GP28/GP29), `SYS:NETLINK?`; heartbeat reservation moves to GP26 | `src/netlink*`, `netlink_test/`, `docs/` |
| C19 | HTTPS, SSH and MQTT over the link: HTTPS only, SSH keys only with host keys made on first boot, Telnet removed, MQTT publish-only over TLS | `src/network_netlink.c`, `src/sshd.c`, `sshd_sim.c`, `policy_check.sh`, `docs/` |
| C20 | HTTPS certificate: self-signed on first boot; `SYS:TLS:CSR?` for a provider's certificate; `SYS:TLS:STATUS?` | `src/tls_cert.c`, `tls_test/`, `docs/` |
| C22 | MQTT broker verification: CA required (`SYS:MQTT:CA`), name checked, no plain-TCP fallback; TLS client checking made mandatory; connection slots sized for TLS | `src/mqtt.c`, `mqtt_tls_test/`, `docs/` |
| C23 | HTTPS certificate renewal from step-ca, renew-only: mutual-TLS renewal at half-life with back-off, new certificate for new handshakes without restarting HTTPS, RAM only; `SYS:TLS:RENEW:*` | `src/tls_renew.c`, `renew_test/`, `docs/` |
| C24 | Renewal survives reboots and outages: each renewed certificate saved to flash; an expired one renewed with a token signed by the same key (step-ca `allowRenewalAfterExpiry`) | `src/tls_renew.c`, `renew_test/`, `docs/` |
| C25 | Grounding and power domains: one ground reference (USB, or floating with Wi-Fi), no bond to the Cubix; CUBIX fan-port findings; meter checks; SAFE-01 isolation requirement | `docs/` |
| C21 | Wi-Fi module firmware (ESP32-C3, ESP-IDF v5.4): PPP server to the RP2350, outbound NAT, HTTPS/SSH forwards only from the allow-list with the client address kept, no direct route to 10.42.0.x; USB console | `wifi_module/`, `docs/` |
| C06 | Fans at full speed from power-on: the K80 profiles keep every fan PWM output at 100% through the PWM set-up until the first `update_outputs()` (these fans stop at 0%); no low pulse in the pre-setup either | `src/pwm.c`, `src/fanpico.c`, `pwm_boot_sim.c`, `docs/` |
| C07 | Status line for the K80 test kit's guard (llm.asm `scripts/k80/guard.sh`): `OK` twice a second while core1 is alive, no eFuse fault, every 1-Wire bus OK, every bound probe fresh and every populated fan at speed; `WAIT`/`WARN` while starting or debouncing; latched `FAULT <reasons>` | `src/k80_status.c`, `src/fanpico.c`, `k80_status_test.*`, `docs/` |
| C26 | Isolated "is the Cubix on?" input on board rev B (J5, optocoupler), read with `SYS:CUBIX?`; an indication, not permission to touch | `src/fault_ladder*`, `src/command.c`, `boards/fanpico-0400Z_K80/`, `docs/` |
| Rev 7 | Parts list for the whole cooler with the current choices: FFB0412UHN-SP4Z fans, assembled rev A boards, 12 V supply, wiring, duct hardware and cleaning supplies. Host computer parts are no longer listed | `bom/CUBIX-K80-BOM-Rev7-DRAFT.csv` |
| Rev 8 | Rev 7 with controller board rev B, its fitted optocoupler and the Cubix sense lead | `bom/CUBIX-K80-BOM-Rev8-DRAFT.csv` |
| GP26 | PR #5 integrated the hardware heartbeat; the follow-up aligns pending GP27 state with C07 and checks the latest ladder snapshot | `src/heartbeat_0400z.*`, `src/k80_status.*`, `src/fanpico.c`, `heartbeat_0400z_test.c` |
| Duct | J-shaped intake duct for one K80, revision 2 (CC BY-SA 4.0, not GPL). Never printed or tested | `duct/` |

`contrib/cubix/upstream/` holds a patch for upstream fanpico, prepared
from C22: MQTT broker verification with an optional `SYS:MQTT:CA`. It
contains no CUBIX code and has not been sent upstream; see its README.

## Tests

`contrib/cubix/run_tests.sh` runs the host tests with only a C compiler:
the fault-ladder decoder (1,152 resistor and ADC corner checks), a
debounce/latch simulation of the real `src/fault_ladder.c`, a check of
the `0400Z_K80` pin map, and a four-bus simulation of the real
`src/onewire_multi.c`.

`contrib/cubix/netlink_test/build.sh` runs the real `src/netlink_ppp.c`
against an independent lwIP PPP server over a socketpair: link up, TCP
echo, link loss, reconnect. It needs lwIP (`LWIP_DIR` or `PICO_SDK_PATH`)
and is skipped without it; `run_tests.sh` calls it last.

`contrib/cubix/sshd_sim.c` (run by `run_tests.sh`) checks the netlink
build's SSH rules on the real `src/sshd.c` and `src/ssh_util.c`.
`contrib/cubix/policy_check.sh <fanpico.elf>` checks a built 0400Z_K80
image for code that must not be in it (plain HTTP, Telnet, SNMP).

`contrib/cubix/tls_test/run.sh` (run by `run_tests.sh`) runs the real
`src/tls_cert.c` on the real mbedTLS and checks the certificates and CSRs
with OpenSSL. It needs `PICO_SDK_PATH` and `openssl`.

`contrib/cubix/mqtt_tls_test/run.sh` (run by `run_tests.sh`) connects the
real lwIP MQTT client over the real PPP link to four test brokers: only the
one with the trusted CA and the right name may connect.

`contrib/cubix/renew_test/run.sh` (run by `run_tests.sh`) renews the
HTTPS certificate from a real step-ca over the PPP link and checks that
new connections get each new certificate while an open session keeps
working. It needs the `step` and `step-ca` binaries (`STEP_BIN_DIR`).

`contrib/cubix/pwm_boot_test.sh` (run by `run_tests.sh`) runs the real
`src/pwm.c` on a model of the RP2350's GPIO and PWM hardware and checks
that in the K80 profiles no fan output drops below 100% from reset to the
first `update_outputs()` (C06).

`contrib/cubix/k80_status_test.sh` (run by `run_tests.sh`) runs the real
`src/k80_status.c` and `src/heartbeat_0400z.c` on simulated time,
including pending and invalid ladder state, individual and combined fan/eFuse
faults, and recovery. With `K80_GUARD` set to llm.asm's
`scripts/k80/guard.sh`, it also feeds lines to the real guard in real time (C07).

`contrib/cubix/efuse_budget.py` (Python 3) is a worst-case eFuse fault budget
from datasheet values; it exits non-zero if a check fails.
