# C19: HTTPS, SSH and MQTT over the Wi-Fi module link

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C19. Draft, 2026-12-11.
**Not flashed or built into hardware.** SAFE-01 (the independent power
cutoff) is still required and is not affected by anything here.

## What this step does

C18 gave the RP2350-Zero an IP link through an external Wi-Fi module. C19
runs Fanpico's existing network services over that link, under the policy
the owner chose (allow-list plus SSH keys). The firmware enforces the rules
in code, whatever the stored configuration says.

| Service | Netlink build (0400Z_K80) |
|---|---|
| HTTPS status pages | On when a TLS certificate and key are loaded. Read-only. No login. |
| Plain HTTP | Never started. The plain-HTTP start-up is not in the image. |
| SSH (configuration) | Public-key login only, always required. Password login refused. Not started if no key is configured. |
| SSH host keys | Created on first boot (ed25519 and ecdsa); fingerprints written to the log. |
| Telnet | Removed: no server code and no `SYS:TELNET` commands. |
| SNMP | Not built. |
| MQTT | Publish only, TLS only. Nothing received is acted on, including `WRITE:VSENSOR`. The command topic is not subscribed. |
| Syslog, NTP | Available. NTP needs a configured server, because PPP has no DHCP. |

**Who can connect** is limited in two places:
- **The Wi-Fi module (C20)** forwards the HTTPS and SSH ports only from
  addresses on its allow-list.
- **SSH's own allow-list** (`SYS:SSH:ACLS`) applies on the RP2350 as well.
  This works only if the module keeps the client's source address when it
  forwards (destination NAT without source NAT). That is a C20
  requirement.

## First-time setup (USB console)

There is no password way in, so the SSH key must be loaded over USB
before SSH works:

1. Load a public key:
   `SYS:SSH:PUBKEY:ADD <user> ssh-ed25519 AAAA... <comment>`
2. Turn the SSH server on: `SYS:SSH:SERVER 1`.
3. Optionally, set SSH's allow-list: `SYS:SSH:ACLS <address>/<prefix>,...`.
4. For HTTPS, load a certificate and key: `SYS:TLS:CERT` and
   `SYS:TLS:PKEY` (each asks you to paste PEM).
5. Save (`CONF:SAVE`) and reboot.
6. On the first boot the log shows
   `SSH host key created: ed25519 SHA256:...`. Compare that with the
   fingerprint your SSH client shows on its first connection.
   `SYS:SSH:KEY:LIST` prints the fingerprints again at any time.

## Firmware changes

New files:

| File | What it does |
|---|---|
| `src/network_netlink.c` | The netlink build's network layer. It provides the same functions as `network.c`: starts the link and the services, mirrors the link into the status commands, publishes MQTT, enforces the policy. |
| `src/netlink_compat/pico/cyw43_arch.h` | Stand-in for the radio driver header. Its `cyw43_arch_lwip_begin()/end()` lock calls, used by Fanpico, pico-sshd and the libraries, become netlink's lwIP lock. Nothing else from the radio driver exists, so radio code cannot build by mistake. |

Changed files:

| File | Change |
|---|---|
| `src/netlink_ppp.c`, `src/netlink_rp2.c`, `src/netlink.h` | Recursive lwIP lock, taken around all lwIP work in `netlink_poll()`. |
| `src/lwipopts_netlink.h` | Service options under `NETLINK_SERVICES`: TLS through mbedTLS, HTTPS, MQTT, SNTP. lwIP heap 32 KB. httpd memory pools off, because their set-up lives in the plain-HTTP start-up. |
| `src/sshd.c`, `src/ssh_util.c` | First-boot host keys. Login list built from public keys only. Login always required. Refuses to start with no keys. |
| `src/mqtt.c` | Netlink build: every received command dropped; command topic not subscribed. |
| `src/command.c` | Netlink build: Telnet commands and the Telnet session calls removed. |
| `src/fanpico.h` | `WIFI_SUPPORT` also on `NETLINK_PPP` builds, so the network settings and commands exist. |
| `src/network.c` | Not compiled on netlink builds. |
| `src/fanpico.c` | The link is now started and polled through `network_init()`/`network_poll()`; the C18 direct calls are gone. |
| `CMakeLists.txt` | 0400Z_K80 links the service code. From pico-telnetd, only its password-hash helpers are compiled; pico-sshd uses them. |

Every `NETLINK_PPP` change is behind a preprocessor test, so the other
builds are untouched (see "Builds").

### Locking

On a Pico W, lwIP runs inside the radio driver's background interrupt,
and code takes the driver's lock before calling lwIP. Here lwIP runs from
the core0 loop. `netlink_poll()` holds a recursive mutex while it works,
and every `cyw43_arch_lwip_begin()` takes the same mutex. Core1 code that
logs to syslog waits while core0 is inside lwIP, as it does on a Pico W.
The longest wait would be a TLS handshake, roughly a few hundred
milliseconds; that is estimated, not measured.

## Tests

### SSH rules: `contrib/cubix/sshd_sim.c` (new)

The real `src/sshd.c` and `src/ssh_util.c`, built as the netlink build,
run against stand-ins for wolfSSH, pico-sshd and flash (`stubs_sshd/`).
The test configuration tries to weaken SSH: a password is set, login is
turned off, one key has no user name and one user has no key.

| Area | Checks | Result |
|---|---|---|
| First boot | ed25519 and ecdsa each generated once and saved; no RSA; both fingerprints logged; server loads both keys and starts | 6 ok |
| Login list | exactly the 2 complete keys, in order; no password entry; no nameless or keyless entry; login required although the setting is off | 5 ok |
| Later boot | nothing generated or logged as created; server starts | 3 ok |
| ecdsa generation fails | ed25519 still made; error logged; server starts with one key | 3 ok |
| Flash save fails | error logged and not reported as created; the other key still made | 2 ok |
| No public keys | server not started; reason logged | 2 ok |

All 21 pass.

**Mutation checks** (each change made to a copy of the source):

| Mutation | Failures |
|---|---|
| No first-boot key creation | 16 |
| Login follows the setting | 2 |
| Start with no keys | 3 |
| Keep keys with no user name | 4 |
| Regenerate keys every boot | 3 |
| Also make RSA | 0. The firmware builds wolfSSL with `NO_RSA`, so the key table has no RSA entry and this change does nothing there either. |

### Policy check on the built firmware: `contrib/cubix/policy_check.sh` (new)

This script reads the linked symbols of a `fanpico.elf`:
- **Must be absent:** the plain-HTTP start-up, the Telnet server and
  commands, SNMP.
- **Must be present:** the HTTPS start-up, host-key creation, the netlink
  lock.

On the 0400Z image all 12 pass. As a sanity check, the stock Pico 2 W
image fails 11.

### Full suite

`run_tests.sh` now also runs `sshd_sim`. Exit code 0, every section
passed. The C18 PPP test still passes with the new lock.

### Builds

| Build | Result |
|---|---|
| `0400Z_K80` (RP2350-Zero) | 0 warnings from Fanpico code. A clean build shows wolfSSL's own 4 `sp_int.c` warnings, which the unmodified Pico 2 W build also shows. Text 874,108 bytes (flash is 4 MB); bss 116,832 bytes. |
| `0804D` on Pico 2 W (stock, with Wi-Fi) | Text 1,185,372 bytes, the same as upstream. All 552 shared objects have identical code to a build of upstream main. |
| `0804D` on Pico 2 (stock) | Text 315,868 bytes. All 148 shared objects identical to upstream. |
| `0804D_K80` (Pico 2) | Text 322,044 bytes, unchanged. |

## Not tested, and limits

- **No hardware.** HTTPS, SSH and MQTT have not run over the link. The host
  tests cover the SSH rules and the PPP link separately. The services
  themselves are Fanpico's existing, unmodified code.
- **MQTT over TLS does not check the broker's certificate.** Fanpico
  creates its TLS client with no CA, so the traffic is encrypted but a
  machine-in-the-middle could pose as the broker and capture its password.
  Loading a CA for the broker is a later step.
- **HTTPS needs a certificate and key loaded by hand.** A self-signed
  certificate created on first boot, like the SSH host keys, would remove
  that step; not done here.
- **wolfSSH may still offer "password" as a login method.** Every password
  attempt fails, because no password entry exists.

## Next

- **C20:** Wi-Fi module firmware. PPP server, NAT, and forwards for HTTPS
  and SSH only, from allow-listed addresses, keeping the source address.
  Outgoing MQTT, NTP and syslog. Baud rate 460800.
- **Still open:** C06, C07, the GP26 heartbeat, fan start-up current (sets
  the ITIMER cap), the reverse-polarity part, the supply choice and float
  check, the carrier schematic, and the BOM row for the module.
