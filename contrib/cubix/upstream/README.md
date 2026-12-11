# Upstream patch: MQTT broker verification

A patch for upstream fanpico (`main` at `e86e5b1`), prepared from the
CUBIX C22 work. It contains no CUBIX code. Draft, 2026-12-11. **Nothing
has been sent upstream;** whether and how to report it is the owner's
decision.

File: `0001-MQTT-verify-the-broker-when-a-CA-certificate-is-configured.patch`
(apply with `git am`; applies cleanly to `e86e5b1`).

## The problem in upstream fanpico

Affects the Pico W and Pico 2 W builds with MQTT and `SYS:MQTT:TLS ON`,
which is the default.

1. **The broker is never verified.** `src/mqtt.c` creates its TLS
   configuration with `altcp_tls_create_config_client(NULL, 0)`: no CA,
   and no server name is ever given to TLS.
2. **Failed checks are let through anyway.** fanpico doesn't set
   `ALTCP_MBEDTLS_AUTHMODE`, so lwIP's default applies:
   `MBEDTLS_SSL_VERIFY_OPTIONAL`, under which a failed certificate check is
   noted and the connection goes ahead.
3. **Plain-text fallback.** If the TLS configuration can't be created,
   the code logs a warning and connects without TLS, to the TLS port.

Result: anyone who can answer on the broker's address (spoofed DNS, ARP
on the LAN, a rogue access point) receives the MQTT username and
password, and can then send commands over MQTT if `SYS:MQTT:SCPI` is on.
TLS still stops passive eavesdropping.

## What the patch does

| Change | Effect |
|---|---|
| New `SYS:MQTT:CA` (paste PEM, `?` to show, `DELETE`) | Stores the broker's CA certificate as `mqtt-ca.pem`; it is checked to parse before saving. Documented in `commands.md`. |
| `ALTCP_MBEDTLS_AUTHMODE` in `lwipopts.h` | `REQUIRED` for a TLS client that was given a CA; lwIP's default otherwise. The macro is expanded inside `altcp_tls_create_config(int is_server, ..., int have_ca)`, in both lwIP's and the Pico SDK's copy. |
| Server name set after `mqtt_client_connect()` | While the lwIP lock is still held, so it's in place before the handshake. The certificate must match `SYS:MQTT:SERVER`. |
| No CA loaded | **Unchanged behaviour**, plus a log warning that the broker isn't verified. |
| TLS setup fails | Don't connect; retry in 90 s. No plain-TCP fallback. |
| HTTPS server | Unchanged. |

**Compatibility:** existing setups keep working exactly as before until
a CA is loaded. A broker reached by IP address needs that address in its
certificate's subjectAltName once a CA is loaded (not tested).

## Checks

- **Builds:** `0804D` on Pico 2 W builds with no new warnings (only
  wolfSSL's own 4 in `sp_int.c`, as upstream); text grows by 3,136 bytes.
  On Pico 2 (no Wi-Fi) the image is the same size as upstream.
- **Host test** (`mqtt_test/`): the real lwIP MQTT client, the Pico SDK's
  `altcp_tls_mbedtls.c` and mbedTLS 3.6.6 with upstream's mbedTLS config
  and the patched auth mode, against four test brokers. The transport is
  the CUBIX PPP link (it only carries the bytes).

| Case | Result |
|---|---|
| With the CA: trusted CA, right name | connects, broker gets the CONNECT |
| With the CA: other CA / wrong name / self-signed | refused; broker never receives any MQTT data or the password |
| No CA: all four brokers | connect, as before (the unverified case the warning is about) |

Mutation checks:

| Mutation | Failures |
|---|---|
| lwIP default auth mode (no patch to `lwipopts.h`) | 6: all three impostors get the password |
| `REQUIRED` for every client, ignoring `have_ca` | 4: every no-CA setup stops connecting (why the `have_ca` condition matters) |
| Server name not set | 2: the genuine broker is refused too |

Run: `PICO_SDK_PATH=... UPSTREAM_SRC=<patched upstream>/src contrib/cubix/upstream/mqtt_test/run.sh`

**Not tested:** real hardware, a real broker (Mosquitto etc.), a broker
reached by IP address.

## Suggested route upstream

This is a credential-exposure bug, so report it privately first rather
than in a public issue: GitHub's "Report a vulnerability" button on the
repository's Security tab if the maintainer has it turned on, otherwise
contact the maintainer directly and offer the patch. A pull request can
follow once they're happy for it to be public.

Draft message (edit freely):

> Hi, I found that with `SYS:MQTT:TLS ON` fanpico doesn't verify the MQTT
> broker's certificate: the client TLS config has no CA, and lwIP's
> default auth mode (`VERIFY_OPTIONAL`) lets failed checks through, so
> anyone who can impersonate the broker's address gets the MQTT
> credentials. It also falls back to plain TCP if TLS setup fails. I
> have a small patch: an optional `SYS:MQTT:CA` command, verification
> required only when a CA is loaded (no change for existing setups), the
> server name checked, and no plain-text fallback. Tested on the host
> against good and impostor brokers. Happy to send it however you
> prefer.
