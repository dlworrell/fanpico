# C18: Wi-Fi module link (PPP over UART)

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C18. Draft, 2026-12-11.
**Not flashed or built into hardware.** SAFE-01 (the independent power
cutoff) is still required and is not affected by anything here.

## What this step does

The RP2350-Zero has no radio. Earlier, the owner chose an external Wi-Fi
module with monitoring over HTTPS and changes only over SSH with keys.
C18 builds the first layer of that: an IP link between the RP2350 and the
module over a serial line.

```
 browser / ssh / MQTT broker
          |  (TLS or SSH, end to end)
     Wi-Fi network
          |
   Wi-Fi module (ESP32 class)      <- C20: PPP server, NAT, port forwards
          |  UART0, 460800 baud, PPP
   RP2350-Zero (lwIP, PPP client)  <- C18: this step
          |
   HTTPS, SSH, MQTT-TLS servers    <- C19: moved onto this link
```

The TLS and SSH keys stay on the RP2350. The module only forwards
encrypted traffic and never holds a key, so a compromised module cannot
read or forge commands.

## Pin changes (0400Z_K80)

| Pin | C14 to C17 | C18 |
|---|---|---|
| GP26 | reserved: 12 V monitor (ADC0) | reserved: heartbeat to the cutoff |
| GP28 | reserved: heartbeat | Wi-Fi module UART0 TX |
| GP29 | spare | Wi-Fi module UART0 RX |

- GP28/GP29 are the RP2350's UART0 TX/RX (function 2). `pinmap_check`
  now checks this.
- The separate 12 V monitor is dropped. Loss of the 12 V supply is still
  seen in two ways: the input eFuse's PG flag on the fault ladder (C17),
  and every tach reading zero.
- **BOM note:** the Rev 6 PROT-04 note still lists "the GP26 12 V
  divider". It is no longer needed. The next BOM revision drops it and adds
  the Wi-Fi module row.
- No flow-control pins are left on the header. The firmware copes with
  that: see "Firmware" below.

## Firmware

New files:

| File | What it does |
|---|---|
| `src/netlink_ppp.c` | PPP client: dials, tracks the link, redials with back-off. Has no hardware code, so the host test runs this exact file. |
| `src/netlink_rp2.c` | UART0 driver with interrupt-fed receive and transmit rings; lwIP time hooks |
| `src/netlink.h`, `src/netlink_port.h` | Interfaces |
| `src/lwipopts_netlink.h` | lwIP options: IPv4, TCP, UDP, DNS, PPP over serial; no Ethernet, DHCP or PPP authentication |

Changed files:
- `CMakeLists.txt` sets `NETLINK_PPP=1` and links lwIP and PPP only for
  `FANPICO_BOARD=0400Z_K80`.
- `src/lwipopts.h` uses the netlink options when `NETLINK_PPP` is set. With
  it unset, the file expands to exactly the same 773 macros as before.
- `src/fanpico.c` starts the link in setup and polls it on every pass of
  the core0 loop.
- `src/command.c` adds `SYS:NETLINK?`.
- `src/bi_decl.c` names GP28/GP29.
- `src/boards/0400Z_K80.h` gets the pins and the baud rate.

Behaviour:
- **Dialling.** At boot the RP2350 starts dialling, and keeps redialling
  until the module answers. After any failure it waits before trying
  again. The wait starts at 1 s, doubles up to 30 s, and resets once the
  link is up.
- **Addresses.** The module assigns them during PPP negotiation (IPCP);
  there is no DHCP.
- **Dead-link detection.** The RP2350 sends an LCP echo every 5 s. After
  3 unanswered echoes, plus two Terminate-Requests 2 s apart, it reports
  the link down. That should take about 20–25 s. This figure is
  calculated, not measured on hardware.
- **Retry timer.** lwIP's PPP retry timer was cut from 6 s to 2 s. At the
  default 6 s, the Terminate-Request phase alone took 12 s. The host test
  caught this (see below).
- **Lost bytes.** There is no flow control. The receive ring is 8 KB,
  about 180 ms of traffic at 460800 baud, which covers a stall in the
  core0 loop. Bytes lost to a full ring or a UART FIFO overrun are counted.
  PPP throws away the damaged frame and TCP resends it. The transmit ring
  is 4 KB; a frame that doesn't fit is dropped whole and counted.
- **Speed.** At 460800 baud the link carries about 46 KB/s, plenty for
  status pages and SSH.
- **No PPP authentication.** The UART is a short wire inside the
  enclosure. All remote access is protected end to end by TLS and SSH.

### `SYS:NETLINK?`

Reply format:

```
<state>,<local ip>,<peer ip>,<ups>,<drops>,<overruns>
UP,10.42.0.2,10.42.0.1,1,0,0
```

- `state` is one of `CONNECTING`, `UP` or `WAIT` (waiting to redial); `OFF` means lwIP could not start.
- `overruns` counts bytes or frames lost in the UART rings.

## Tests

### Host test: `contrib/cubix/netlink_test/`

The real `src/netlink_ppp.c` runs as the client. An independent lwIP
instance in a separate process acts as the PPP server, standing in for
the module. A socketpair plays the serial wire. The Linux kernel in this
build container has no PPP support, so `pppd` could not be used.

| # | Check | Result |
|---|---|---|
| 1 | No module: client keeps trying, no crash | ok |
| 2 | Module 1 arrives (3 s of the client's dialling already queued on the wire): link comes up | ok |
| 3 | Address 10.42.0.2 assigned by the module | ok |
| 4 | Module opens TCP to the client's port 7: echo verified across PPP | ok |
| 5 | Module 1 dies: link loss detected (1 s echoes in the test) | ok |
| 6 | Drop counted | ok |
| 7 | Module 2 arrives: link comes up again by itself | ok |
| 8 | New address 10.42.0.3 | ok |
| 9 | Back-off reset once the link is up | ok |
| 10 | TCP echo verified again | ok |
| 11 | Link came up exactly twice | ok |

**What the test found.** The first run failed check 5. lwIP's default
6 s retry timer made link-loss detection take about 20 s even with 1 s
echoes. Cutting the timer to 2 s fixed it, and the same cut applies on
the hardware.

**Mutation checks.** Each change to the client was made by hand, then
restored:

| Mutation | Failures |
|---|---|
| Never redial | 5 (module 2 never connects) |
| Back-off never resets | 1 (check 9, added after this mutation first survived) |
| Drops not counted | 1 |

`run_tests.sh` now runs this test after the others. It needs lwIP from
`LWIP_DIR` or `PICO_SDK_PATH`, skips if neither is set, and takes about a
minute. Full suite result: exit code 0, every section passed.

### Firmware builds

| Build | Result |
|---|---|
| `0400Z_K80` (RP2350-Zero) | 0 warnings. Text 287,084 → 337,284 bytes (+50 KB lwIP and PPP); bss 32,600 → 90,800 bytes. picotool lists GP28/GP29 as the Wi-Fi link UART. UF2 SHA-256 `0005185f…68fc9790`. |
| `0804D` stock (Pico 2) | Text 315,868 bytes, unchanged. All 148 shared object files have identical code to the unmodified-tree reference. The linked image differs only in the build date and the order of linker veneers. |
| `0804D_K80` (Pico 2) | Text 322,044 bytes, unchanged. |

## Not done yet

- **No hardware.** Nothing has run on an RP2350 or with a real module. The
  UART driver (interrupt rings, FIFO handling) is only compile-checked;
  the host test replaces it with a socketpair.
- **C19.** Move HTTPS, SSH and MQTT-TLS onto this link with the agreed
  policy:
  - HTTPS only;
  - SSH with public keys only, no password login;
  - Telnet never started;
  - MQTT remote commands forced off.
- **C20.** Wi-Fi module firmware: PPP server, NAT, and forwards for the
  HTTPS, SSH and MQTT ports only. The baud rate must match.
- **BOM.** Add the module row; drop the GP26 divider.
- **Still open from before:** C06, C07, the heartbeat on GP26, fan
  start-up current (sets the ITIMER cap), the reverse-polarity part, the
  actual supply choice and float check, and the carrier schematic.
