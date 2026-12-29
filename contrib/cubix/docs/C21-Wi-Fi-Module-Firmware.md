# C21: Wi-Fi module firmware (ESP32-C3)

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C21. Draft, 2026-12-11.
**Not flashed or built into hardware.** SAFE-01 (the independent power
cutoff) is still required and is not affected by anything here.

C18 gave the RP2350 an IP link over a serial line, and C19, C20, C22–C24
put HTTPS, SSH, MQTT and certificate renewal on it. C21 is the other end:
firmware for the Wi-Fi module. (Earlier notes call this step C20; the
numbers moved when the certificate work came first.)

## Choices

- **Chip: ESP32-C3.**
  - Its built-in USB serial port carries the module's console, so UART1
    is free for the PPP link.
  - Small boards exist, for example the Seeed XIAO ESP32C3.
  - The code is plain ESP-IDF and should also build for other ESP32
    chips, but only the C3 build was made.
- **ESP-IDF v5.4.2:** its lwIP (esp-lwip) has NAT and port mapping built
  in, and a PPP server mode.
- **The module only routes.** It terminates no connection for the RP2350
  and holds no TLS or SSH key, as C18 required.

## What the firmware does

Code: `contrib/cubix/wifi_module/` (see its README for wiring, building,
flashing and the console).

| Part | What it does |
|---|---|
| PPP server (UART1, 460800 baud) | Gives the RP2350 10.42.0.2 and the module's Wi-Fi DNS server; no PPP authentication. LCP echo every 5 s: a powered-off RP2350 is noticed (estimated 25–30 s: three missed 5 s echoes, then two 6 s Terminate-Requests; about 15 s with the test's 1 s echoes), and the module then waits for it to dial again |
| Outbound NAT | The RP2350's DNS, SNTP, MQTT and step-ca traffic leaves with the module's Wi-Fi address |
| Inbound forwards | TCP only, to the RP2350's HTTPS (443) and SSH (22) only, from allow-listed sources only. The client's address is kept (C19's SSH allow-list needs it) |
| Filter | An lwIP input hook that runs before NAT. It drops TCP to a forwarded port from anyone not allow-listed, and **anything addressed into 10.42.0.0/24** |
| Configuration | USB console only: `status`, `show`, `wifi`, `allow`, `forward`, `save`, `reboot`. Kept in NVS. The defaults forward nothing in (empty allow-list) |

Files:

| File | Role |
|---|---|
| `main/module_core.c/.h` | Allow-list, forwards, filter decision, config validation, console parser. Plain C, unit-tested |
| `main/module_net.c/.h` | PPP server, NAT, port maps, filter hook. lwIP raw API only, so the same file runs in the firmware and the host test |
| `main/main.c` | ESP-IDF: Wi-Fi station with reconnect back-off, UART1, NVS, USB console. lwIP calls go through `tcpip_callback`; the console edits a copy of the settings, swapped in inside the lwIP thread |
| `main/module_hooks.h`, `CMakeLists.txt` | Injects the filter hook into ESP-IDF's lwIP, the way ESP-IDF's own vlan example does |
| `sdkconfig.defaults`, `main/Kconfig.projbuild` | ESP32-C3, USB console, PPP server, IP forwarding, NAT, port maps, LCP echo; pins and baud rate |

## Found while building it

1. **A direct route around the forwards.**
   - NAT in esp-lwip needs IP forwarding turned on. A LAN host could then
     add a route to 10.42.0.0/24 through the module and reach the RP2350
     on any port, past the allow-list.
   - TCP happened to fail, because the RP2350's reply gets NATed and the
     handshake breaks. But the SYN still arrives, and **UDP gets
     through**.
   - The filter now drops everything from Wi-Fi addressed into the link
     subnet. The test checks it with UDP; without the rule that check
     fails.
2. **esp-lwip's `ip_portmap_add` can create duplicates.** When a mapping
   for the port already exists, it updates it and then keeps looking for
   a free slot. Re-adding the forwards on every Wi-Fi reconnect would
   slowly fill the table. The module removes every copy before adding.
3. **LCP echo is off by default in ESP-IDF.** The module would never
   notice a powered-off RP2350. It's now on: 5 s, 3 misses.
4. **Order matters:** NAT can only be enabled while the PPP interface is
   up, and enabling it sets up the port-map table. So the forwards are
   (re)applied after the link is up and the Wi-Fi address is known,
   never before.

These are from reading esp-lwip's source (`ip4.c`, `ip4_napt.c` in
ESP-IDF v5.4.2), not assumptions; the hook runs before NAT in
`ip4_input()`.

## Tests

### `test/run_core.sh`: 28/28

Allow-list parsing (host bits, bad octets and prefixes rejected), matching,
the filter rules (including the link-subnet rule), forwards (only to 443
and 22, no duplicates, at most 4), console commands (password never shown,
short Wi-Fi passwords refused), and validation of saved settings.

### `test/nat/run.sh`: 25/25

Three programs talk over socketpairs:
- **RP2350:** the firmware's real C18 PPP client on upstream lwIP, with
  listeners on 443, 22 and 80.
- **Module:** esp-lwip (ESP-IDF's own lwIP, built natively with the
  firmware's NAT, port-map and PPP-server options and its filter hook),
  running the firmware's `module_net.c` and `module_core.c`.
- **LAN host:** can change its address to play an allowed or a refused
  client.

| Area | Checks |
|---|---|
| Link up, 10.42.0.2 assigned, the module's DNS server passed on | 2 |
| HTTPS and SSH from an allow-listed client reach the RP2350, which sees the client's real address | 3 |
| From a client not on the allow-list: no answer, the RP2350 never sees it, the filter counted the drops | 4 |
| Port 80 (not forwarded) refused, the RP2350's listener never reached | 2 |
| Routing straight to 10.42.0.2: TCP on 80 and 443 blocked, UDP never arrives | 3 |
| The RP2350's outbound TCP and UDP work and are NATed | 3 |
| An allow-list change works at once (old client out, new client in); forwarding port 80 refused | 3 |
| RP2350 restarts at once: link back, forward works | 2 |
| RP2350 off: the module notices; RP2350 back: link and forward work | 3 |

**Mutation checks** (each change made to `module_net.c`, test run):

| Mutation | Failed checks |
|---|---|
| Filter hook does nothing | 7 |
| Link-subnet rule removed | 1 (the UDP check) |
| NAT not enabled on the PPP link | 11 |
| No re-listen after the link dies | 2 (the power-off phase) |

The last two were missed by the first version of the test. The UDP check
and the power-off phase were added to catch them.

### Firmware build

ESP-IDF v5.4.2 with its RISC-V toolchain (GCC 14.2), both from Espressif's
download server.

| Result | |
|---|---|
| Warnings | **0** in the whole build |
| Image | `cubix_wifi_module.bin`, 849,824 bytes; 19% of the app partition free |
| SHA-256 | `e067e466…7ab671` |
| Checked in the image | lwIP's `ip4_input` calls the filter hook; NAT, port maps and the PPP server are linked in; `sdkconfig` has NAT, PPP server and LCP echo set |

### `run_tests.sh`

Steps 11 (core) and 12 (NAT) added. Result: exit code 0, 216 "ok" lines.

## Not tested, and limits

- **No hardware.** Not tested on real Wi-Fi, a real UART, the USB
  console, NVS storage, or the Wi-Fi reconnect logic. The ESP-IDF glue
  (`main.c`) is only compile-checked.
- **Power:** the ESP32-C3 draws peaks of roughly 350 mA at 3.3 V while
  transmitting (Espressif's datasheet figures). C17's budget allowed
  0.3 A for the logic and the module together. **Check the board's 5 V
  regulator and the module's own regulator against these peaks** before
  relying on it.
- **The Wi-Fi password is stored in flash unencrypted.** The ESP32-C3 can
  encrypt flash and NVS, but turning that on burns eFuses for good, so
  it's left as the owner's decision.
- **IPv4 only.** PPP is set up without IPv6.
- **Allow-list by source address only.** On a shared Wi-Fi network,
  addresses can be spoofed on the local segment. The real protection is
  still TLS and SSH keys on the RP2350; the allow-list only narrows who
  can try.
- **BOM:** the module row is still to be added (with the power check
  above).

## Next

Still open: C06 (fans at 0% during boot), C07 (`OK`/`FAULT` line), the
GP26 heartbeat, SAFE-01, the module BOM row and power check, and the
hardware items in the session log.
