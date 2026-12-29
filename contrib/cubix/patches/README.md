# CUBIX patches

These are historical iteration archives, not the current Rev B firmware. For the integrated GP26 behavior use the repository source and [current review](../docs/REV-B-GP26-RECONCILIATION.md); do not reapply old patches to main.

Each iteration's change as a `git format-patch` file, the same file that is
posted to the project's Dropbox folder. Apply with `git am` onto the commit
named below; the result matches the branch commit exactly.

| Patch | Applies onto | Gives |
|---|---|---|
| `C18-wifi-module-link.patch` | `c61f902` (C17) | `8b03eb1` (C18) |
| `C19-secure-services.patch` | `19a10ed` (C18 patch file) | `30b6435` (C19) |
| `C20-https-certificate.patch` | `5571523` (C19 patch file) | `6bb9d0c` (C20) |
| `C22-mqtt-broker-verification.patch` | `7df09ef` (C20 patch file) | `2a97497` (C22) |
| `C23-certificate-renewal.patch` | `69e9c0f` (upstream patch package) | `43bbc31` (C23) |
| `C24-renewal-reboots-expiry.patch` | `02a51ea` (C23 patch file) | `1641f48` (C24) |
| `C21-wifi-module-firmware.patch` | `5becfb8` (C25) | `7fd1239` (C21) |
| `C06-full-speed-from-power-on.patch` | `1bea6e0` (C21 patch file) | `cfa3cd8` (C06) |
| `C07-status-line-for-the-kit-guard.patch` | `be3b1c2` (C06 patch file) | `70afebb` (C07) |
