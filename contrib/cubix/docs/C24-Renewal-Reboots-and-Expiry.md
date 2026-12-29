# C24: certificate renewal that survives reboots and outages

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C24. Draft, 2026-12-11.
**Not flashed or built into hardware.** SAFE-01 (the independent power
cutoff) is still required and is not affected by anything here.

C23 kept renewed certificates in RAM only. So a controller that was off
longer than one certificate lifetime came back unable to renew: step-ca
only renews over mutual TLS while the certificate is still valid. C24
adds both fixes that were chosen.

## What changed

1. **Each renewed certificate is saved to flash** (`cert.pem`, the full
   chain), the way step's own renewer writes its files on Linux.
   - After a reboot, the latest certificate is served from the first
     handshake and renewed normally.
   - The write happens from the renewal poll loop, never inside an lwIP
     callback, and not while holding the lwIP lock.
   - Flash wear: LittleFS spreads its writes, so even one renewal every
     15 minutes is far below the flash's rated erase cycles over many
     years.
2. **An expired certificate is renewed with a token**, the way
   `step ca renew` does when step-ca allows renewal after expiry:
   - when the clock is set (SNTP) and the certificate has expired, the
     controller doesn't try mutual TLS, which can't work any more;
   - it sends `Authorization: Bearer <token>` instead. The token is a
     JWT signed with the same private key (ES256), carrying the expired
     certificate chain in its `x5cInsecure` header;
   - claims: `iss` = `step-ca-client/1.0`, `sub` = the certificate's CN,
     `aud` = `https://<server>/1.0/renew`, valid for 5 minutes, with a
     random `jti` (step-ca accepts each token once).
   - It stays **renew-only**: same key, same identity. step-ca checks
     that the expired certificate chains to its root and that the token
     is signed by that certificate's key.
   - It needs step-ca's `allowRenewalAfterExpiry` claim (globally or on
     the provisioner). Without it step-ca refuses (HTTP 401); the
     controller logs this once and keeps retrying with back-off.

These were checked against step-ca v0.30.2's source, not guessed:
`AuthorizeRenewToken` in `authority/authorize.go`, and
`ParseX5cInsecure` in `go.step.sm/crypto/jose`.

### Setting it up

As in C23, plus on step-ca (`ca.json`, in `authority.claims` or the
provisioner's `claims`):

```json
"allowRenewalAfterExpiry": true
```

Without it, saving to flash still covers reboots shorter than one
certificate lifetime.

**Why it's safe enough:** an expired certificate can be renewed only by
whoever holds its private key, which never leaves the controller. If
the controller is lost or its key is exposed, revoke the certificate in
step-ca (`step ca revoke`). Short certificates don't protect against key
theft once renewal after expiry is allowed; revocation does.

### Status

`SYS:TLS:RENEW:STATus?` now also shows how many renewals used a token,
and how many certificates were saved to flash (and whether any save
failed).

## Firmware changes

| File | Change |
|---|---|
| `src/tls_renew.c` | Save to flash from the poll loop; the after-expiry token (`tls_renew_token()`): base64url, ES256 signature converted from DER to r‖s, CN from the certificate. |
| `src/fanpico.h` | Two new prototypes. |

## Tests

`contrib/cubix/renew_test/` now runs four phases against one real
step-ca (v0.30.2):

| Phase | What it shows | Result |
|---|---|---|
| 1. full | The C23 checks, a token can be made, and **every renewal saved to flash**; flash holds the latest certificate | 23/23 |
| 2. reboot | A new controller start on the same flash serves the **saved** certificate from the first handshake, renews it over mutual TLS, and saves that | 4/4 |
| 3. expired, step-ca without `allowRenewalAfterExpiry` | A 1-minute certificate, expired: the token is refused (HTTP 401) and nothing changes | 2/2 |
| 4. expired, step-ca restarted with `allowRenewalAfterExpiry` | Renewed **with a token**; new connections get it; it is saved; OpenSSL confirms the saved certificate is new and valid again | 3/3 + 1 |

Phases 3 and 4 use the same controller code and the same expired
certificate. Only step-ca's setting differs, which shows the refusal in
phase 3 is step-ca's policy, not a malformed token.

**Mutation checks** (each made to `tls_renew.c`, then all four phases
run):

| Mutation | Failures | step-ca's answer |
|---|---|---|
| T1: wrong `iss` | 4: phase 4 fails | "invalid issuer claim (iss)" |
| T2: wrong `aud` | 4: phase 4 fails | "invalid audience claim (aud)" |
| T3: wrong `sub` | 4: phase 4 fails | "invalid subject claim (sub)" |
| T4: DER signature instead of r‖s | 4: phase 4 fails | "error validating renew token" |
| T5: renewals not saved to flash | 8: phases 1, 2 and 4; after the reboot the old certificate is served | none |
| T6: mutual TLS even when expired | 6: phases 3 and 4; step-ca never sees a request | none |

In T1–T4 step-ca's error message names exactly the check that was
broken, so each part of the token is checked independently.

### Other checks

- **`run_tests.sh`:** runs all four phases as step 10. Exit code 0, 163 "ok" lines.
- **`policy_check.sh`:** passes.

### Builds

| Build | Result |
|---|---|
| `0400Z_K80` | No warnings from Fanpico code. Text 902,956 bytes (+2,040 over C23); bss 120,740 (+24). |
| `0804D` on Pico 2 W (stock) | Unchanged: all 552 shared objects identical in code to upstream main. |
| `0804D` on Pico 2 (stock) | Unchanged: all 148 identical. |
| `0804D_K80` | Unchanged, 322,044 bytes. |

## Not tested, and limits

- **No hardware.** Renewal needs the C21 Wi-Fi module firmware to reach
  step-ca.
- **Token renewal needs the clock.** Without SNTP the controller can't
  tell that its certificate has expired, and can't date a token. It
  keeps trying mutual TLS, which step-ca refuses once the certificate
  has expired.
- **A failed save to flash** is logged and counted. The certificate in
  RAM keeps being served and renewed, and the next renewal tries to
  save again.
- **Host names** are still untested; the test reaches step-ca by IP
  address.

## Next

The grounding note (with the CUBIX fan-port findings), then C21 (Wi-Fi
module firmware). Still open: C06, C07, the GP26 heartbeat, and the
hardware items in the session log.
