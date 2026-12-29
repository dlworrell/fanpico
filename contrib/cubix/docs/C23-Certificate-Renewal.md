# C23: HTTPS certificate renewal from step-ca (renew-only)

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C23. Draft, 2026-12-11.
**Not flashed or built into hardware.** SAFE-01 (the independent power
cutoff) is still required and is not affected by anything here.

## What it does

The controller keeps its HTTPS certificate fresh from a step-ca server,
the way `step ca renew --daemon` does on a Linux host. It is
**renew-only**: the controller never makes a new key or asks for a new
identity, it only renews the certificate it already has.

- **Renewal:** `POST /1.0/renew` to step-ca over TLS, authenticated by
  the current certificate and the existing private key (mutual TLS). The
  key never leaves the controller.
- **Trusting step-ca:** step-ca's own certificate must chain to the root
  loaded with `SYS:TLS:RENEW:CA` and match the configured server name.
  If either check fails, the controller doesn't connect.
- **Accepting the result:** the new chain must carry the controller's
  own public key and chain to that root. Anything else is refused and
  the current certificate stays.
- **When:** at half of the remaining lifetime when the clock is set
  (SNTP), otherwise at half of the certificate's lifetime counted from
  when it arrived. A 30-minute certificate is renewed after about 15
  minutes.
- **Retries:** if step-ca can't be reached or refuses, the controller
  retries after 15 s, 30 s, 60 s and so on, up to an eighth of the
  lifetime (at least 30 s, at most 10 minutes). It keeps serving the
  current certificate meanwhile.
- **Hot reload:** each new HTTPS connection gets the newest certificate.
  Open sessions are not touched; a TLS session doesn't need the server
  certificate after its handshake. The previous certificate stays in
  memory until the next renewal, in case a handshake was in progress.
  HTTPS is never restarted.
- **RAM only:** renewed certificates are not written to flash. After a
  reboot, the certificate in flash (the enrollment certificate) is
  served and renewed again about 10 seconds after the network is up.

The test checks what matters: not that a certificate changed in memory,
but that a **fresh handshake** after renewal presents the new
certificate's serial.

## Setting it up

1. On the step-ca host, get the root: `step ca root root_ca.crt`.
2. On the controller, get a signing request: `SYS:TLS:CSR?` (from C20;
   it uses the controller's existing key). Save it as `cubix.csr`.
3. Sign it with the lifetime you want, for example
   `step ca sign cubix.csr cubix.crt --not-after 24h`. **step-ca keeps
   that lifetime on every renewal.**
4. On the controller:
   - `SYS:TLS:CERT`: paste `cubix.crt`. On this build both blocks of
     step-ca's bundle are kept (certificate and intermediate), so the
     full chain is served from boot.
   - `SYS:TLS:RENEW:CA`: paste `root_ca.crt`.
   - `SYS:TLS:RENEW:SERVER ca.example.lan:9000` (host name or IP
     address, and port; the default port is 443).
5. Reboot, then check with `SYS:TLS:RENEW:STATUS?`.

The Wi-Fi module must let the controller reach step-ca (C21).

### Commands (netlink build)

| Command | What it does |
|---|---|
| `SYS:TLS:RENEW:CA` | Paste step-ca's root certificate (PEM; must parse). `?` shows it, `DELETE` removes it. Used after a reboot. |
| `SYS:TLS:RENEW:SERVer host[:port]` | Where step-ca is. Empty turns renewal off. `?` shows it. Used after a reboot. |
| `SYS:TLS:RENEW:STATus?` | Serving the flash or the renewed certificate, its serial, lifetime and time left, next renewal, renewal and failure counts, last error. |
| `SYS:TLS:RENEW:NOW` | Renew as soon as possible. |
| `SYS:TLS:CERT` | Changed: on this build it also keeps intermediate certificates pasted after the certificate. |

## Firmware changes

| File | Change |
|---|---|
| `src/tls_renew.c` (new) | The renewal client, checks, schedule, the HTTPS certificate callback, status. |
| `src/network_netlink.c` | HTTPS uses `tls_renew_server_config()`; `network_poll()` calls `tls_renew_poll()`. |
| `src/command.c` | `SYS:TLS:RENEW:*`; `SYS:TLS:CERT` keeps a pasted chain (netlink build only). |
| `src/fanpico.h`, `CMakeLists.txt` | Prototypes; the new file in the netlink build. |

### How the hot reload hooks in

mbedTLS can call a function at each handshake to choose the server
certificate (`mbedtls_ssl_conf_cert_cb()`). lwIP keeps its TLS config
struct private, but the struct's first member is the mbedTLS config, so
the callback is registered through a pointer to it. If lwIP or the Pico
SDK ever reorder that struct, the test fails: new connections would
keep getting the old certificate (mutation M1 below).

## Tests

### `contrib/cubix/renew_test/` (new), against a real step-ca

step-ca v0.30.2 and step v0.31.0, built from source for the test. The
script makes a throwaway CA issuing 3-minute certificates, so renewals
come every 90 seconds or so.

- **Controller side:** the real `src/tls_renew.c`, lwIP, the Pico SDK's
  TLS layer and mbedTLS with the firmware's config, over the real C18
  PPP client. It runs a TLS echo server with exactly the config the
  HTTPS server uses.
- **Stand-in Wi-Fi module:**
  - forwards TCP from the link to step-ca;
  - can block step-ca;
  - runs a TLS client that trusts only the step-ca root and checks the
    name `cubix-k80`, so every probe also proves the served chain is
    valid.

| Check | Result |
|---|---|
| Wrong certificates refused (another key; our key from another CA; garbage); HTTP 401 refused; nothing changes after a refusal | 5 ok |
| Before renewal: a new connection gets the enrollment certificate; a long-lived session opens and works | 3 ok |
| First renewal; a new connection gets the **new** serial; the earlier session still works | 3 ok |
| step-ca blocked: 2 failed attempts with back-off, current certificate still served | 2 ok |
| step-ca back: a retry renews; new connections get it; the first session still works | 3 ok |
| Next renewal comes on its own at half-life (within 150 s, where the full lifetime would be about 180 s); new connections get it; the session opened before **every** renewal still works | 3 ok |

Together with the link and setup checks, **21 of 21 pass**. The
long-lived session was opened with the enrollment certificate, which
was freed from memory two renewals later. It kept working, which shows
open sessions don't depend on the certificate.

**Mutation checks** (each change made to `tls_renew.c`, test run):

| Mutation | Failures |
|---|---|
| M1: certificate callback not registered | 3: new connections keep the old certificate |
| M2: step-ca's name not set for the check | 6: no renewal succeeds |
| M3: new certificate's key not checked | 12: a certificate for another key is installed |
| M4: chain to the root not checked | 12: a certificate from another CA is installed |
| M5: renew at the full remaining lifetime | 2: the scheduled renewal is late |

**Leaf-only enrollment** (diagnostic, `RENEW_TEST_LEAF_ONLY=1`): when
flash holds only the certificate without its intermediate, renewal
still works, because step-ca accepts it. Until the first renewal,
though, clients can't verify the server. That's why `SYS:TLS:CERT` now
keeps the chain.

### Other checks

- **`run_tests.sh`:** runs the renewal test as step 10 (skipped if
  `step` or `step-ca` isn't installed). Exit code 0, 145 "ok" lines.
- **`policy_check.sh`:** now also requires the renewal code in the
  0400Z image. All checks pass.

### Builds

| Build | Result |
|---|---|
| `0400Z_K80` | No warnings from Fanpico code. Text 900,916 bytes (+8,304); bss 120,716 (+1,164). |
| `0804D` on Pico 2 W (stock) | Unchanged: all 552 shared objects identical in code to upstream main. |
| `0804D` on Pico 2 (stock) | Unchanged: all 148 identical. |
| `0804D_K80` | Unchanged, 322,044 bytes. |

## Not tested, and limits

- **No hardware.** The renewal path needs the C21 Wi-Fi module firmware
  to reach step-ca.
- **Host names:** the test reached step-ca by IP address (mbedTLS
  matched the IP address in step-ca's certificate). DNS lookup is in the
  code but not tested.
- **Reboots and long outages: needs a decision.** step-ca renews over
  mutual TLS only while the certificate is still valid, and keeps the
  original lifetime on every renewal. So:
  - with short certificates (for example 30 minutes), a controller that
    is off longer than that comes back with an expired enrollment
    certificate and can't renew. It logs this, and needs a new
    certificate pasted;
  - making the enrollment certificate long-lived doesn't help, because
    every renewal would be long-lived too.
- **Dates are not checked on the controller** (no reliable clock at
  boot), as in C22.
- **RAM:** each renewal opens one TLS connection, about 20 KB of heap
  for a few seconds. The two kept chains take about 2–3 KB.

## Next

**Decision needed (C24), for surviving reboots with short-lived
certificates:**

1. **Save each renewed certificate to flash.** This is what step's own
   renewer does on Linux. Flash wear isn't a real limit: LittleFS
   spreads writes, and 96 writes a day comes to far fewer erase cycles
   than the flash is rated for over many years. A reboot still needs to
   come back before the certificate expires.
2. **Renew after expiry** with step-ca's `allowRenewalAfterExpiry`
   option. The controller signs a short token with its key instead of
   using mutual TLS. This needs SNTP time, and still uses the same key
   and identity, so it stays renew-only.
3. Both.

Still open: C21 (Wi-Fi module firmware), C06 (fans at 0% during boot),
C07 (`OK`/`FAULT` line), the GP26 heartbeat, the grounding note, and the
hardware items in the session log.
