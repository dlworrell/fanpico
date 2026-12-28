# CUBIX K80 Wi-Fi module firmware (C21)

ESP-IDF v5.4 application for an **ESP32-C3** module (for example a Seeed
XIAO ESP32C3). It joins Wi-Fi as a station and gives the RP2350 controller
its network over a serial PPP link (C18).

```
 browser / ssh            MQTT broker, step-ca, SNTP, DNS
        |  in: HTTPS, SSH          ^  out: NAT
     Wi-Fi network                 |
        |                          |
   ESP32-C3 module: PPP server, NAT, forwards, allow-list
        |  UART1, 460800 baud, PPP (10.42.0.1 <-> 10.42.0.2)
   RP2350-Zero controller (TLS and SSH keys stay here)
```

## What it does

- **PPP server** on UART1 towards the RP2350. It gives the RP2350
  10.42.0.2 and its own Wi-Fi DNS server, and has no PPP authentication
  (the UART wires are the trust boundary). It sends LCP echoes every 5 s,
  notices a powered-off RP2350, and waits for it to dial again.
- **Outbound NAT** for everything the RP2350 starts (DNS, SNTP, MQTT,
  step-ca), using esp-lwip's NAPT.
- **Inbound forwards: TCP only, to the RP2350's HTTPS (443) and SSH (22)
  only, from allow-listed addresses only.** Forwarding rewrites only the
  destination, so the RP2350 sees the client's real address and its own
  SSH allow-list keeps working (C19).
- **No direct route to the RP2350.** NAT needs IP forwarding, which would
  let a LAN host route straight to 10.42.0.2 on any port. Anything from
  Wi-Fi addressed into 10.42.0.0/24 is dropped.
- **No network service of its own.** Configuration is over the USB
  console only. The module holds the Wi-Fi password but **no TLS or SSH
  keys**: HTTPS and SSH pass through it end to end.

## Wiring

| RP2350-Zero (0400Z_K80) | ESP32-C3 (XIAO pin) |
|---|---|
| GP28, UART0 TX | GPIO20, RX (D7) |
| GP29, UART0 RX | GPIO21, TX (D6) |
| GND | GND |
| 5 V rail | 5V |

The pins and baud rate can be changed in `menuconfig` ("CUBIX K80 Wi-Fi
module"); the baud rate must match the RP2350 (C18).

**Grounding (C25):** the module's USB port is a ground connection too.
Plug it in only for setup, like the RP2350's USB, or into the same Mac.

## Building and flashing

```
. $IDF_PATH/export.sh            # ESP-IDF v5.4
cd contrib/cubix/wifi_module
idf.py build                     # target esp32c3 comes from sdkconfig.defaults
idf.py -p /dev/ttyACM0 flash monitor
```

## Console (USB)

| Command | What it does |
|---|---|
| `status` | Wi-Fi address, link to the RP2350, packets allowed and dropped on the forwarded ports |
| `show` | Settings (the Wi-Fi password is never shown) |
| `wifi <ssid> <password>` | Network to join; used after `save` and `reboot` |
| `allow <a.b.c.d/n>[,...]` | Who may reach HTTPS and SSH (up to 16). In effect at once |
| `allow none` | Nobody (the default) |
| `forward <ext>:<443\|22>[,...]` | Which module ports lead to the RP2350's HTTPS and SSH (default `443:443,22:22`). Nothing else can be forwarded |
| `save` / `reboot` | Store settings in flash / restart |

**Out of the box the allow-list is empty, so nothing gets in** until you
set one, for example `allow 192.168.1.0/24` then `save`.

## Tests

- `test/run_core.sh`: the allow-list, forwards, filter rules and console
  parser (28 checks).
- `test/nat/run.sh`: esp-lwip (ESP-IDF's own lwIP, built natively) running
  this firmware's `module_net.c` and `module_core.c`, between the RP2350's
  real C18 PPP client and a LAN host (25 checks). Needs `PICO_SDK_PATH` and
  `IDF_PATH`.

Both run from `contrib/cubix/run_tests.sh`.
