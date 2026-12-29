# C20: HTTPS certificate, self-signed at first, provider-issued when wanted

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C20. Draft, 2026-12-11.
**Not flashed or built into hardware.** SAFE-01 (the independent power
cutoff) is still required and is not affected by anything here.

## What this step does

In C19, HTTPS started only after a certificate and key were pasted in over
USB. Now the device makes its own on first boot, and can later move to a
certificate from a provider without the private key ever leaving it.

| Situation | What happens at boot |
|---|---|
| No key, no certificate (first boot) | A new ECDSA P-256 key and a self-signed certificate for it are made and saved. The log shows `HTTPS certificate created (self-signed, new key): CN=<name> SHA256 <fingerprint>`. |
| Key and certificate present | Nothing changes, whoever issued the certificate. |
| Key present, certificate deleted | A new self-signed certificate is made for the **existing** key. |
| Certificate present, key missing | Nothing is created or deleted. HTTPS stays off and the log says why. |
| Certificate does not match the key | HTTPS stays off; the log points to `SYS:TLS:STATUS?`. |

The certificate is issued for `<name>` and `<name>.local`, where
`<name>` is the configured hostname, or `fanpico-<serial number>` if none
is set. It is valid from 2025 to 2049: the clock isn't set yet on first
boot, so the dates are fixed. It is a server certificate (not a CA) for
TLS server authentication.

**Browsers warn about a self-signed certificate.** That is expected.
Compare the fingerprint the browser shows with the one in the log, or
from `SYS:TLS:STATUS?`. If they match, the connection is to this device.

## Using a certificate from a provider

This works with your own CA, or with a public CA that can validate the
name some other way, for example by DNS.

1. On the device: `SYS:TLS:CSR?` prints a certificate signing request
   (PEM) for the device's own key, asking for both names.
2. Submit it to the provider. They return a certificate.
3. On the device: `SYS:TLS:CERT`, then paste the certificate.
4. Check with `SYS:TLS:STATUS?`. It should show the provider as issuer
   and `Matches key: yes`.
5. Reboot. HTTPS now uses the provider's certificate. It is never
   replaced automatically.

To go back to self-signed: `SYS:TLS:CERT DELETE` and reboot. The key is
kept and a new self-signed certificate is made for it.

`SYS:TLS:PKEY` still lets you import a key made elsewhere, with its
certificate.

**Why not fetch a certificate automatically (ACME / Let's Encrypt)?** It
doesn't suit this device:
- ACME's web check needs plain HTTP on port 80 reachable from the
  internet. This build has no plain HTTP, and the module only forwards
  ports to allow-listed addresses.
- ACME's DNS check would need DNS-provider credentials stored on the
  controller.

The CSR route gets the same result and keeps both the key and any
credentials off the device.

## Commands (netlink build)

| Command | What it does |
|---|---|
| `SYS:TLS:STATUS?` | Subject, issuer, self-signed or CA-issued, validity, SHA-256 fingerprint, whether it matches the key. |
| `SYS:TLS:CSR?` | Prints a CSR for the device key. |
| `SYS:TLS:CERT` | Existing: paste a certificate (`?` shows it, `DELETE` removes it). |
| `SYS:TLS:PKEY` | Existing: paste a key. |

## Firmware changes

| File | Change |
|---|---|
| `src/tls_cert.c` (new) | Key and self-signed certificate on first boot; CSR; status; key/certificate match check. Uses mbedTLS, already in the image for HTTPS. |
| `src/network_netlink.c` | Before starting HTTPS: make the certificate if needed, check it matches the key. |
| `src/command.c` | `SYS:TLS:CSR?` and `SYS:TLS:STATUS?` (netlink build only). |
| `src/mbedtls_config.h` | Netlink build only: mbedTLS key, PEM, certificate and CSR writing. |
| `CMakeLists.txt` | Adds `tls_cert.c`, and mbedTLS's `x509write.c`, which the SDK's mbedTLS source list leaves out although its certificate writers need it. |

## Tests

### `contrib/cubix/tls_test/` (new)

The real `src/tls_cert.c` runs on the real mbedTLS (the SDK's copy, built
with the firmware's own `mbedtls_config.h`). *Correction (C22): when this
note was first written the test actually loaded mbedTLS's default config;
it now uses the firmware's, and still passes.* "Flash" is a directory, so
OpenSSL can check every result independently.

| Area | Checks | Result |
|---|---|---|
| First boot | key and certificate made; stored NUL-terminated as the firmware expects; logged fingerprint equals OpenSSL's | 3 ok |
| The certificate (checked by OpenSSL) | ECDSA P-256; ecdsa-with-SHA256; CN; both DNS names; not a CA; server authentication; self-signature verifies; matches the key | 8 ok |
| Use | firmware's match check passes; a real TLS handshake (OpenSSL server with these files, client trusting the certificate) verifies | 2 ok |
| Later boot | nothing changes | 1 ok |
| Certificate deleted | new certificate, same key, matching | 2 ok |
| CSR | OpenSSL verifies its signature; it is for the device key; asks for both names | 3 ok |
| Provider round trip | a test CA signs the CSR, the result is installed: matches the key; status shows the CA as issuer; not replaced on the next boot | 3 ok |
| Wrong certificate | mismatch detected; status says `NO` | 2 ok |
| Certificate without key | refused; certificate left alone | 1 ok |
| No hostname | CN is `fanpico-<serial>` | 1 ok |
| Randomness | two first boots make different keys | 1 ok |

All 26 pass.

The first run failed the two name checks. Both names were present, but
mbedTLS writes them in reverse order and the test expected a fixed order.
The test now checks each name separately, and the code builds the list so
the plain name comes first.

**Mutation checks** (each change made to a copy of `tls_cert.c`; every
check still runs after the first failure):

| Mutation | Failures |
|---|---|
| Never create a certificate | 20 |
| Regenerate every boot (would replace a provider's certificate) | 3 |
| New key even when one exists | 1 |
| Key/certificate match check always passes | 2 |
| No subject-alternative names | 1 |
| Issue a CA certificate | 1 |

### Other checks

- **`policy_check.sh`** now also requires the certificate code in the
  image. All checks pass on the 0400Z build.
- **`run_tests.sh`** runs the certificate test last. It needs
  `PICO_SDK_PATH` and `openssl` and is skipped without them. Exit code 0,
  every section passed (114 "ok" lines).

### Builds

| Build | Result |
|---|---|
| `0400Z_K80` | No warnings from Fanpico code. Text 874,108 → 891,212 bytes (+17 KB). |
| `0804D` on Pico 2 W (stock) | Text 1,185,372 bytes. All 552 shared objects identical in code to upstream main. |
| `0804D` on Pico 2 (stock) | Text 315,868 bytes. All 148 identical. |
| `0804D_K80` | Text 322,044 bytes, unchanged. |

## Not tested, and limits

- **No hardware.** Key generation time on the RP2350 is not measured. An
  ECDSA P-256 key and one signature should take well under a few seconds.
  It happens once, before the watchdog starts.
- **The firmware's own TLS server was not run with these files.** The
  test proves the files are valid and usable by a TLS server (OpenSSL's),
  and that mbedTLS parses them as the firmware does. The firmware's HTTPS
  server itself is unchanged C19 code.
- **The self-signed certificate does not expire until 2049.** If you
  prefer shorter lifetimes, use a provider's certificate.

## Next

- **C21:** Wi-Fi module firmware. This was C20 before this step was added.
- **Still open:** MQTT broker certificate checking (needs a CA loaded),
  C06, C07, the GP26 heartbeat, fan start-up current, the reverse-polarity
  part, the supply choice, the carrier schematic, and the BOM row for the
  module.
