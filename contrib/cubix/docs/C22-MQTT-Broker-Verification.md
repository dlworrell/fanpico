# C22: MQTT broker verification, and TLS fixes found on the way

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C22. Draft, 2026-12-11.
**Not flashed or built into hardware.** SAFE-01 (the independent power
cutoff) is still required and is not affected by anything here.

(C21, the Wi-Fi module firmware, comes after this step.)

## What was broken

1. **The broker was never checked.** Fanpico opened its TLS connection to
   the MQTT broker with no CA, so any machine answering on the broker's
   address got the connection and the broker password.
2. **Loading a CA would not have fixed it.** lwIP's TLS layer defaults to
   `MBEDTLS_SSL_VERIFY_OPTIONAL`: a failed certificate check is noted and
   the connection goes ahead anyway. The test below shows that with this
   default, all three impostor brokers receive the password (mutation M1).
3. **The broker's name was never checked.** Fanpico connects to an
   address and never gave TLS the broker's hostname, so a certificate for
   any name from the same CA would pass. mbedTLS 3.6 refuses to verify at
   all without a hostname, so a CA-only fix would also have stopped every
   connection (mutation M2).
4. **Silent fallback to plain TCP.** If the TLS setup failed, Fanpico's
   code went on without TLS, sending the password in the clear to the TLS
   port.
5. **Too few connection slots for HTTPS.** Each TLS connection or listener
   uses two of lwIP's "altcp" slots, and that pool is sized from the TCP
   connection limit, which C18 had set to 8. The HTTPS listener plus MQTT
   left room for only two HTTPS connections, fewer than a browser opens at
   once. The test broker found this first: its four listeners used all
   eight slots, and every connection was reset.

## What the netlink build does now

- **A CA is required.** Load the broker's CA certificate with
  `SYS:MQTT:CA`. It is checked as it is pasted, and used after a reboot.
  Without it, MQTT does not start and the log says why.
- **The certificate must chain to that CA and match the broker's name**
  (the configured `SYS:MQTT:SERVER` name). Otherwise the connection is
  dropped before anything is sent.
- **TLS only, never a plain-TCP fallback.** If TLS can't be set up, there
  is no connection.
- **Required checking for TLS clients only.** lwIP uses one setting for
  servers and clients. It is now set per side: TLS clients must verify the
  server; the HTTPS server asks browsers for no certificate (before, it
  asked optionally).
- **More connection slots:** 16 TCP connections and enough altcp slots for
  all of them plus the listeners. This adds 2,720 bytes of RAM.

Because the check is against the CA, **the broker can renew its own
certificate as often as it likes** (every 15 minutes in a short-lived
setup) with nothing sent to the controller. Only a change of CA needs
`SYS:MQTT:CA`.

### Commands (netlink build)

| Command | What it does |
|---|---|
| `SYS:MQTT:CA` | Paste the broker's CA certificate (PEM). It must parse as a certificate. |
| `SYS:MQTT:CA?` | Shows the CA's subject, validity and the PEM. |
| `SYS:MQTT:CA DELETE` | Removes it (MQTT stops after the next reboot). |

## Firmware changes

| File | Change |
|---|---|
| `src/mqtt.c` | Netlink build: client TLS from the stored CA, refuse without it; set the TLS hostname right after connecting (lwIP is still locked, so it is in place before the handshake starts); no plain-TCP fallback. |
| `src/lwipopts_netlink.h` | `ALTCP_MBEDTLS_AUTHMODE` per side (required for clients, none for the server). 16 TCP connections; altcp slots sized for TLS. |
| `src/command.c`, `src/tls_cert.c` | `SYS:MQTT:CA`, with a parse check. |
| `src/network_netlink.c` | MQTT starts only with TLS on and a CA loaded. |
| `src/fanpico.h` | `MQTT_CA_FILE`, prototypes. |

### About the auth-mode setting

`ALTCP_MBEDTLS_AUTHMODE` is a macro that lwIP expands inside
`altcp_tls_create_config(int is_server, ...)`, so the setting can use
`is_server`. This is true both in lwIP's copy and in the Pico SDK's
patched `altcp_tls_mbedtls.c`, which is the one the firmware builds. If
that function changes, the build fails rather than silently changing
behaviour.

## Tests

### `contrib/cubix/mqtt_tls_test/` (new)

This is the real lwIP MQTT client and the SDK's real TLS layer (mbedTLS,
with the firmware's own config and the netlink lwIP options), running over
the real C18 PPP client. A stand-in module process runs a minimal TLS MQTT
broker on four ports:

| Broker | Expected | Result |
|---|---|---|
| broker.test, signed by the trusted CA | connects; receives the CONNECT | ok, ok |
| broker.test, signed by another CA | refused; never receives any MQTT data or the password | ok, ok |
| other.test, signed by the trusted CA | refused; nothing received | ok, ok |
| broker.test, self-signed | refused; nothing received | ok, ok |

Together with the PPP link and the CA setup, 10 of 10 checks pass.

The connection sequence (CA-only client config, `mqtt_client_connect()`,
then the hostname while lwIP is still locked) copies `src/mqtt.c`; the
rest of `mqtt.c` needs too much of Fanpico to run on the host.

**Mutation checks:**

| Mutation | Failures |
|---|---|
| M1: lwIP's default (optional) checking | 6: all three impostors get the connection and the password |
| M2: hostname not set | 2: the good broker is refused too |

### Correction to C20

The C20 note says its certificate test ran mbedTLS "with the firmware's
own `mbedtls_config.h`". That was wrong when it was written. The test
named the config file in a way that made mbedTLS load its own default
config instead. Both host tests now use the firmware's route
(`pico_mbedtls_config.h`, which includes `src/mbedtls_config.h`), and the
C20 test still passes all 26 checks. (Proof that the firmware config is
in use: the test now has to supply `mbedtls_ms_time()`, which only the
firmware config asks for.)

### Other checks

- **`run_tests.sh`:** runs the MQTT test last. Exit code 0, every section
  passed (124 "ok" lines).
- **`policy_check.sh`:** now also requires the CA check in the image. All
  checks pass on the 0400Z build.

### Builds

| Build | Result |
|---|---|
| `0400Z_K80` | No warnings from Fanpico code. Text 892,612 bytes; bss 119,552 (+2,720 for the connection slots). |
| `0804D` on Pico 2 W (stock) | Text 1,185,372 bytes. All 552 shared objects identical in code to upstream main. |
| `0804D` on Pico 2 (stock) | Text 315,868 bytes. All 148 identical. |
| `0804D_K80` | Text 322,044 bytes, unchanged. |

## Not tested, and limits

- **No hardware**, and no real broker such as Mosquitto. The test broker
  only answers CONNECT.
- **Certificate dates are not checked on the controller.** Its clock is
  unset until NTP runs, so mbedTLS's date checks are off. A broker with an
  expired certificate from the right CA would be accepted. With
  short-lived broker certificates this matters little.
- **RAM:** each TLS session needs about 20 KB of heap (16 KB receive
  buffer, 4 KB send). The new limits allow more concurrent sessions than
  before; the real limit on the RP2350 has not been measured.

## Next

- **C23:** step-ca renewer on the controller, renew-only. Short-lived
  HTTPS certificates held in RAM, hot reload for new handshakes, retries
  while the old certificate is still valid. Tested by checking that a
  fresh handshake after rotation presents the new serial and that an open
  session survives.
- **C21:** Wi-Fi module firmware.
- **Still open:** C06 (fans at 0% during boot), C07 (`OK`/`FAULT` line),
  the GP26 heartbeat, and the hardware items in the session log.
