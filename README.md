# Fanpico — Cubix 0400Z_K80 Rev B and original fan controllers

## FANPICO-0400Z_K80 — Cubix / Tesla K80 cooling controller (Rev B prototype)

**Current Cubix development:** Rev B, prototype / quote-only. [Build plans](contrib/cubix/UNIFIED_BUILD.md) · [Board and KiCad files](boards/fanpico-0400Z_K80/) · [Duct and enclosure](contrib/cubix/duct/) · [Fault/heartbeat review](contrib/cubix/docs/REV-B-GP26-RECONCILIATION.md).

This fork extends the original Fanpico project with a purpose-built controller
for four passive NVIDIA Tesla K80 accelerator cards in a Cubix Xpander Desktop
Elite. Rather than imitate a motherboard fan controller, the **0400Z_K80** is
designed as a standalone cooling subsystem. The board uses the Waveshare
**RP2350-Zero** and a separate Seeed XIAO ESP32-C3 Wi-Fi module.

![FANPICO-0400Z_K80 Rev B PCB render](boards/fanpico-0400Z_K80/board.png)

*Rev B KiCad board render, not a photographed or qualified production PCB.
The original Fanpico models and firmware profiles remain available.*

### How Rev B differs from the stock boards

| Firmware profile | Fans / motherboard inputs | Tach | 1-Wire buses | Cubix safeguards |
|---|---:|---|---|---|
| 0200 | 2 / 0 | Direct | 1 | Stock controller |
| 0401D | 4 / 1 | Direct | 1 | Stock controller |
| 0804 | 8 / 4 | Direct | None | Stock controller |
| 0804D | 8 / 4 | Multiplexed | 1 (shared) | Stock controller |
| 0804D_K80 | 8 / 4 | Multiplexed | 1 (dedicated) | C07 guard; GP27 fault ladder |
| **0400Z_K80 Rev B** | **4 / 0** | **Direct** | **4 independent** | **C07, GP27 ladder, GP26 watchdog, J5 isolated power sense** |

The stock models remain supported; the new board is a distinct hardware and
firmware profile, not a replacement for their pinouts. The OSHW badge and CI
badges in the original project section refer to upstream, not Rev B certification.

### Why a new board?

The stock 0401D has four fan outputs and one motherboard input; the 0804D
has eight fan outputs and four motherboard inputs. Both use the full-size
Raspberry Pi Pico footprint. The Cubix application needs one high-static-pressure
40 mm PWM fan per K80, two temperature probes per card and no motherboard
fan interface. The smaller RP2350-Zero exposes a different set of GPIOs:
this is a new PCB and firmware profile, not a drop-in replacement.

- **Four dedicated fan channels**, each with a direct tachometer input,
  branch eFuse and PWM interface, powered from an independent 12 V fan rail.
- **Four independent 1-Wire buses**, one per K80, for up to eight digital
  DS18B20 probes (two intended per card). Separate buses limit the effect
  of a fault on one card's probe harness.
- **Dedicated SPI LCD** for local status; stock analog thermistor and
  I²C/OLED interfaces are not fitted.
- **100 × 100 mm, four-layer Rev B PCB**, 2 oz finished outer and 1 oz inner
  copper, input eFuse, per-fan protection and isolated Cubix power sensing.
  The factory Cubix chassis fan remains on the Cubix.
- **Cooling-specific firmware:** the K80 profile starts fans at full speed,
  monitors tach, temperature buses and eFuse flags, and reports status
  independently of the host operating system.

The earlier 0804D_K80 is a firmware adaptation for Pico 2 on the 0804D layout;
it retains eight outputs, four inputs and the tach multiplexer, with a dedicated
1-Wire bus on GP28 and the GP27 fault ladder. The 0400Z_K80 is the dedicated
four-card carrier.

### Why Wi-Fi and PPP instead of a permanent host cable?

The Mac Pro and Cubix already share a ground reference through the PCIe
expansion connection and protective earth. The separate 12 V controller
supply is intended to float relative to that system. Fans, probes, LCD,
logic and Wi-Fi module share the **controller's local ground**.

A permanent USB or other conductive host link introduces a ground reference.
If the controller were also bonded to the Cubix chassis, or an unintended
bond through a fan frame or probe mount existed, that would close a second
return path. The design therefore uses Wi-Fi in normal operation, with USB
reserved for controlled setup or bench testing. It leaves the original
Mac–Cubix protective earth and PCIe grounding intact. A suitable floating
supply and isolated probe/fan mounting must be verified in hardware; Wi-Fi
alone does not establish electrical isolation. Rev B J5 senses Cubix 12 V
through an optocoupler without intentionally bonding the ground planes.

```text
 Mac Pro 5,1  <====== PCIe expansion link ======> Cubix / four K80s
   |                                                  |
   +------ existing host/chassis ground system -------+
                                                      :
                           Rev B J5 optically isolated sense
                                                      :
 Wi-Fi network ~~~ ESP32-C3 <--- UART/PPP ---> RP2350-Zero
                       |                           |
                       +-- local controller ground+
                                                   +-- four fans
                                                   +-- four probe buses
                                                   +-- local LCD
                      Independent floating 12 V supply
```

The RP2350-Zero has no onboard Wi-Fi radio. The ESP32-C3 provides Wi-Fi
station connectivity, PPP server, outbound NAT and restricted inbound
forwarding. The local UART carries PPP at 460800 baud; the RP2350 runs
the lwIP PPP client. GP28 TX connects to the module's RX (XIAO D7 / GPIO20),
and GP29 RX to its TX (D6 / GPIO21); both modules are on the controller's
local ground. This gives the controller an IP connection without
a host USB tether or host-side driver. HTTPS status and key-only SSH
terminate on the RP2350; the module forwards allowed traffic and does not
hold its TLS/SSH private keys. MQTT is publish-only over TLS. The netlink
profile excludes plain HTTP, Telnet and SNMP. These are firmware design
properties and host-test evidence, not a security certification or measured
wireless reliability guarantee.

Read [C18: PPP link](contrib/cubix/docs/C18-Wi-Fi-Module-Link.md),
[C19: network service policy](contrib/cubix/docs/C19-Secure-Services-Over-Netlink.md),
[C25: grounding and power domains](contrib/cubix/docs/C25-Grounding-and-Power-Domains.md),
[C26: isolated power sense](contrib/cubix/docs/C26-Cubix-Power-Sense.md)
and [ESP32-C3 firmware](contrib/cubix/wifi_module/README.md).

### Pinout comparison

These are **GPIO numbers**, not physical module pin numbers. The stock
profiles use the full-size Pico GPIO allocation; the Zero uses only its
edge header (GP0–GP15 and GP26–GP29). GP16 is the onboard WS2812 LED and
GP17–GP25 underside pads are not used. The profiles are not pin-compatible.

| Function | Stock 0401D | Stock 0804D | 0400Z_K80 Rev B |
|---|---|---|---|
| Fan PWM (fan order) | GP4–7 | GP4–11 | GP0–3 (PWM0A/B, PWM1A/B) |
| Fan tach (fan order) | GP18–21 direct | GP26 multiplexer; selectors GP22/21/20 | GP4, GP5, GP10, GP11 direct |
| Motherboard PWM inputs | GP13 | GP13/15/17/19 | None |
| Motherboard tach outputs | GP16 | GP12/14/16/18 | None |
| External analog temperature | GP27/28 | GP27/28 | None; these GPIOs have other roles |
| 1-Wire | GP15, one bus | GP0, shared with serial | GP12/13/14/15, four buses |
| LCD SCK / MOSI | GP10 / GP11 | GP2 / GP3, shared | GP6 / GP7, dedicated SPI0 |
| LCD DC / CS | GP8 / GP9 | GP0 / GP1 | GP8 / GP9 |
| LCD reset | GP12 | No dedicated GPIO | No dedicated GPIO |
| I²C SDA / SCL | GP2 / GP3 | GP2 / GP3 | Not fitted |
| TTL console UART TX / RX | GP0 / GP1 | GP0 / GP1 | No external TTL console; USB for setup |
| Board status LED | GP25 | GP25 | GP16 onboard WS2812 (not driven by current firmware) |
| Independent watchdog heartbeat | — | — | GP26 firmware-driven health heartbeat |
| eFuse fault and Cubix sense | — | — | GP27 (ADC1), shared fault ladder |
| Dedicated Wi-Fi PPP UART | — | — | GP28 TX / GP29 RX, UART0 |

#### Rev B connector map

| Connector | Role |
|---|---|
| J1 | Independent 12 V input |
| J11–J14 | Four fan channels: ground, 12 V, tach, PWM |
| J21–J24 | Four independent 1-Wire buses: ground, data, 3.3 V |
| J3 | 2.8-inch SPI LCD interface |
| J4 | Independent cutoff interface and rearm control |
| J5 | Optically isolated Cubix 12 V sense (indication only) |
| U4 / U5 | RP2350-Zero controller / ESP32-C3 Wi-Fi bridge |

Source of truth: [0400Z_K80](src/boards/0400Z_K80.h),
[0401D](src/boards/0401D.h), [0804D](src/boards/0804D.h),
[0804D_K80](src/boards/0804D_K80.h) and the
[Rev B board documentation and schematic](boards/fanpico-0400Z_K80/README.md).

### The two heartbeat mechanisms

The system has two distinct heartbeat paths:

- **Host software guard (C07):** firmware emits a status line every 500 ms
  (`OK`, `WAIT`, `WARN`, latched `FAULT`) based on core liveness, fan RPM,
  eFuse (including an unread ladder), bus and bound-probe checks. The existing llm.asm guard expects the
  USB serial stream; this is useful during controlled bring-up, not a
  replacement for an independent cutoff. The current minimum bound probe
  count is one, so an `OK` line alone cannot prove all eight intended
  probes are bound, fresh and correctly assigned. Acceptance must check
  both probes on every card.
- **Hardware watchdog (GP26 / SAFE-01):** Donovan's
  [heartbeat implementation](src/heartbeat_0400z.c) and
  [header](src/heartbeat_0400z.h) provide a firmware-driven 10 Hz square wave (50 ms half-period) and hold
  the output low when the supplied health condition is false. This uses
  the RP2350's existing timebase, not a separate free-running oscillator;
  continued pulses must depend on healthy firmware execution. Rev B
  uses GP26 for the external hardware watchdog. PR #5 integrated the module
  into the 0400Z_K80 target and core0 polling loop. The shared C07 decision
  now includes a pending GP27 ladder reading; GP26 also checks the latest
  copied core0 ladder state between C07 evaluations. J5 reports Cubix power
  separately; it is not itself a fault or proof of mains isolation.
  Host tests exercise the recipient predicate; target timing and independent
  physical cutoff qualification remain unverified. J5 cannot open a stuck relay.

See [C06: PWM from power-on](contrib/cubix/docs/C06-Full-Speed-From-Power-On.md),
[C07: host status](contrib/cubix/docs/C07-Status-Line-For-The-Kit-Guard.md)
and [Rev B limitations](boards/fanpico-0400Z_K80/README.md#what-is-not-proven).

**Prototype, not a production release.** The PCB and ducts have not been
physically qualified. A controller fault, loss of a fan or probe, or a
stuck cutoff must not leave a loaded K80 system without independent
protection. A successful host test or CAD export is not electrical,
thermal or mechanical acceptance. SAFE-01 and the physical verification
gates remain open.

### Build, manufacturing and enclosure files

The dedicated build profile is:

```sh
cmake -S . -B build-k80 -DPICO_BOARD=waveshare_rp2350_zero -DFANPICO_BOARD=0400Z_K80
cmake --build build-k80
```

Build the Wi-Fi module separately with ESP-IDF v5.4. This is a prototype
build, not a release UF2 or authorization to flash or power the system.

[Unified build plans, firmware, KiCad/Gerbers, BOMs and enclosure sources](contrib/cubix/UNIFIED_BUILD.md).

[Offline Python quote-package automation](contrib/cubix/UNIFIED_BUILD.md#quote-automation-offline-by-default).

![Cubix cooling concept animation](contrib/cubix/duct/render/cubix-concept.gif)

[Open the full-resolution 720p MP4](contrib/cubix/duct/render/cubix-concept.mp4) (silent, 10 seconds).

Illustrative concept only; prototype safety and physical validation remain open.

## Original Fanpico project

[![Upstream CI](https://github.com/tjko/fanpico/actions/workflows/cmake.yml/badge.svg)](https://github.com/tjko/fanpico/actions/workflows/cmake.yml)
[![Upstream CodeQL](https://github.com/tjko/fanpico/actions/workflows/codeql.yml/badge.svg)](https://github.com/tjko/fanpico/actions/workflows/codeql.yml)

<p><a href="https://certification.oshwa.org/us002599.html" title="Open Source Hardware Association Certificate"><img align="right" width="10%" src="images/fanpico-oshw.svg" alt="[OSHW] US002599 | Certified open source hardware | oshwa.org/cert"></a></p>


Fanpico is a smart PWM (PC) fan controller based around [Raspberry Pi Pico](https://www.raspberrypi.com/documentation/microcontrollers/raspberry-pi-pico.html) (RP2040 MCU). Fanpico operates as standalone controller that can be configured and left running. It does not require any drivers and doesn't care what OS is being used. FanPico is an Open-source hardware (OSHW) project.

[![FanPico-0804D](images/fanpico-0804D-v1.3-small.jpg)](images/fanpico-0804D-v1.3-large.jpg?raw=true)
[![FanPico-0401D](images/fanpico-0401D-small.jpg)](images/fanpico-0401D-large.jpg?raw=true)

## What is it for?
* Fanpico is for customizing fan "curves" to fine tune how your motherboard controlled fans run.
* Fine tuning fan speeds to easily balance airflow.
* Controlling fan based on temperature sensor input.
* Monitoring fan speeds and behaviour as well as monitoring what exactly motherboard is doing.
* Fanpico works also as standalong controller for other things than a PC, it's been used  controlling fans on 3D printers and on enclosed network equipment racks, etc..

## Features
* Controls up to 8 fans.
* Connect up to 4 motherboard fan outputs.
* Connect up to 2 remote temperature probes (plus onboard "ambient" temperature sensor).
* Support for [1-Wire Temperature sensors](https://github.com/tjko/fanpico/wiki/1%E2%80%90Wire-Temperature-Sensors-with-FanPico) (up to 8 sensors)
* Support for [I2C Temperature sensors](https://github.com/tjko/fanpico/wiki/I2C-Temperature-Sensors-with-FanPico) (up to 8 sensors)
* [OLED](https://github.com/tjko/fanpico/wiki/OLED-(I2C)-Display-Support) and [LCD](https://github.com/tjko/fanpico/wiki/LCD-(SPI)-Panel-Connection) display support (boards where model name ends with "D").
* Can be powered from motherboard fan outputs or using auxiliary power connector (4-Pin Floppy or DC Barrel jack connector).
* Ability to define custom fan "curves" for each fan.
* Ability to provide custom tachometer (fan RPM) output signal back to motherboard.
* Support for Locked Rotor (Alarm) signal fans (allows using regular tachometer fans with system expecting Locked Rotor Alarm fans and vice versa).
* Control fans from any motherboard PWM signal or from temperature sensors.
* OS Independent, no drivers or software needed.
* Configuration stored on the device itself (in the flash memory).
* SCPI "like" programming interface (see [Command Reference](commands.md))
* Monitor each fan and motherboard output signals as well as temperatures.
* [WiFi support](https://github.com/tjko/fanpico/wiki/FanPico-Network-Interface) if opting to mount Pico W on the board.
  * [HTTP server](https://github.com/tjko/fanpico/wiki/Fanpico-HTTP-Server) with TLS (HTTPS) support.
  * [MQTT client](https://github.com/tjko/fanpico/wiki/FanPico-MQTT-Tutorial) with TLS support for logging data and to receive commands.
  * [Home Assistant](https://github.com/tjko/fanpico/wiki/FanPico-Home-Assistant-(MQTT-Discovery)-Support) support using MQTT Discovery feature.
  * Telnet server for configuration and monitoring.
  * [SSH server](https://github.com/tjko/fanpico/wiki/Fanpico-Using-SSH-Server) for configuration and monitoring (experimental).
  * [SNMP Agent](https://github.com/tjko/fanpico/wiki/SNMP-Agent-Usage) for monitoring.


### Interfaces

* Serial "Console". Primary method for configuring/monitoring FanPico units is via (USB) Serial console (some units also have 3.3V TTL Serial connection).
* Desktop application (that polls FanPico using SCPI commands over the console connection): [FanPico Monitor](https://github.com/tjko/fanpico-monitor)
* Web Interface (available when using _Pico W_) over WiFi

   [![FanPico](images/fanpico-web-small.png)](images/fanpico-web.png?raw=true)

For more documentation check [FanPico Wiki](https://github.com/tjko/fanpico/wiki)

## Sponsors
I would like to thank following sponsors, who have helped FanPico project:

* PCBWay


## Where can I get one?
Currently Fanpico is available as a DIY project.
Check discussion forums for places to purchase Kits or PCBs: [Places to Purchase FanPico](https://github.com/tjko/fanpico/discussions/12)

(Instructions for building the kit are in [FanPico Wiki](https://github.com/tjko/fanpico/wiki))

However, if there is sufficient interest, then ready-made units may be made available for sale.
If you'd be interested in purchasing FanPico pease indicate your interest here: [FanPico Forum](https://github.com/tjko/fanpico/discussions/9)

### DIY Option
You can upload the Kerber files (found under boards directory) to your favorite PCB maker website and get your boards produced in matter of days.
Component list (BOM or bill of materials) is found under boards directory as well along with the electrical schematics.

NOTE, check [discussions forum](https://github.com/tjko/fanpico/discussions/) for giveaways for free PCBs.

### Review Units
If you are member of press (or YouTuber) and would like to review/test Fanpico. Please contact me via email.


## How Can I help?
* Build your own FanPico and provide feedback, suggestions (see discussion forums).
* If you're into electronics new/improved board designs are most welcome.
* If you're into programming:
  - Create cool (desktop) program that allows easily configuring FanPico boards (with ability to "draw" fan curves, etc..) and to monitor Fan statuses.
  - Help improve the firmware.
* If you're into graphics (or web) design:
  - Help create cool (but lightweight) web interface
  - Create better logo for FanPico
* As this is Open (Source) Hardware Project, if you like to build (and sell) assembled boards or DIY kits, you'd be most welcome...
* You can always donate (and get your name added to the Sponsors section, if you so wish).


## Hardware
Fanpico is Open Source Hardware, reference design is provided for the "0804" model (8 fan outputs and 4 motherboard fan inputs), and "0804D" model that adds OLED display support (hence the "D" suffix).


Additional models with different combinations of fan inputs/outputs could be easily designed (takining into account limitations of Raspberry Pi Pico I/O limits). New and improved PCB models/designs are most welcome.

Model "0840D" with (with right-angle connectors and DC power connector):

[![Fanpico-0804D](images/fanpico-0804D-v1.3-dc.jpg)](images/fanpico-0804D-v1.3-dc-large.jpg?raw=true)

Model "0804" without display (with straight connectors):

![Fanpico-0804](images/fanpico-0804.jpg)



### Hardware Design
Fanpico (reference design) utilizes all available I/O pins on a Raspberry Pi Pico.
* Fan PWM outputs are driven by the Pico's PWM hardware.
* Motherboard Fan PWM inputs are read using Pico's PWM hardware.
* Tacho signal output (for motherboard connectors) is generated using Pico's PIO hardware, providing extremely stable tachometer signal.
* Tacho signal inputs (from fans) are read differently in model 0804 and 0804D:
  - 0804: signals are read using GPIO interrupts, measuring all fans simultaneously by counting number of pulses received over a period of time.
  - 0804D: signals are read through multiplexer measuring one fan at a time, by measuring pulse length.
* Temperature readings are done using ADC, with help of a accurrate 3V voltage reference (LM4040). Any NTC (10k or 100k) thermistors can be used as themperature sensors.
* Each FAN output has jumper to select whether fan gets its power from associated MBFAN connector or from the AUX connector
* There is a jumper to select whether power the Fanpico itself from MBFAN1 or AUX connector.

To help design and test Fanpico couple other projects were born:
* [Tiny PicoProbe](https://github.com/tjko/tiny-picoprobe/) - tiny PicoProbe implementation.
* [Fan Test Adapter](https://github.com/tjko/fan-test-adapter/) - adapter to help simulate motherboard fan outputs.

Projects based on FanPico firmware:
* [BrickPico](https://github.com/tjko/brickpico/) - (LEGO) LED Light Kit Controller.

### Models (PCB designs)
Currently following models are available:

|Model|Fans (Outputs)|MB Fan (Inputs)|External Temperature Sensors|Display|Notes|
|-----|--------------|---------------|-------------------|--------|-----|
|[FANPICO-0804](boards/fanpico-0804/)|8|4|2|N|First publicly available board (reference design).|
|[FANPICO-0804D](boards/fanpico-0804D/)|8|4|2|Y|Support for OLED (128x64 or 128x128) displays|
|[FANPICO-0401D](boards/fanpico-0401D/)|4|1|2|Y|Adds QWIIC and 1-Wire connectors.|
|[FANPICO-0200](boards/fanpico-0200/)|2|0|2|Y|OLED display supported via QWIIC connector. PCB under development.|
|[FANPICO-0400Z_K80 Rev B](boards/fanpico-0400Z_K80/)|4|0|8 digital (4 buses)|Y (SPI LCD)|RP2350-Zero and ESP32-C3 PPP bridge; Cubix prototype.|

(Stock models have two external analog temperature sensor inputs and one additional internal MCU temperature sensor; the 0400Z_K80 uses digital 1-Wire probes and the RP2350 internal sensor.)

Stock models ending with "D" support OLED status displays. The 0400Z_K80 Rev B uses a dedicated SPI LCD instead.


OLED panel directly mounted on the PCB:

![FanPico OLED Display](images/oled-status-screen-2.jpg)

LCD Panel attached via a short cable:

![FanPico LCD Display](images/theme-default-480x320-small.jpg)


#### Accessory Boards (PCB designs)
Following accessories are available:

|Model|Info|
|-----|----|
|[OLED-Adapter](boards/oled-adapter/)|Mounting adapter for OLED boards with different pinouts.|
|[Power-Board](boards/power-board/)|Adapter for using high-power fans with FanPico.|


## Firmware
Firmware is developed in C using the Pico SDK. Pre-compiled firmware is released when there is new major features or bug fixes.

Latest pre-compiled firmware image can be found here: [Releases](https://github.com/tjko/fanpico/releases)

To get latest firmware with latest updates/fixes you must compile the firmware from the sources.


### Installing firmware image
Firmware can be installed via the built-in UF2 bootloader on the Raspberry Pi Pico or using the debug header with Picoprobe, etc...

#### Selecting Right Firmware to use
Each release (zip file) contains multiple different firmware files.
Make sure to select firmware for the board you're using and for the pico model ("pico_w" if using Pico W).

Firmware file names have format: fanpico-<board_model>-<pico_model>.uf2
```
fanpico-0401D-pico.uf2
fanpico-0401D-pico_w.uf2
fanpico-0804-pico.uf2
fanpico-0804-pico_w.uf2
fanpico-0804D-pico.uf2
fanpico-0804D-pico_w.uf2
```

#### Upgrading Firmware
Firmware upgrade steps:
* Boot Pico into UF2 bootloader. This can be done in two ways:
  1)  Press and hold "bootsel" button and then press and release "reset" button.
  2)  Issue command: SYS:UPGRADE
* Copy firmware file to the USB mass storage device that appears.
* As soon as firmware copy is complete, Pico will reboot and run the fanpico firmware.

### Building Firmware Images

Raspberry Pi Pico C/C++ SDK is required for compiling the firmware:

#### Requirements / Dependencies
* [Raspberry Pi Pico C/C++ SDK](https://www.raspberrypi.com/documentation/microcontrollers/c_sdk.html)
* [cJSON](https://github.com/DaveGamble/cJSON)
* [pico-lfs](https://github.com/tjko/pico-lfs)
* [ss_oled-lib](https://github.com/tjko/ss_oled-lib)
* [bb_spi_lcd-lib](https://github.com/tjko/bb_spi_lcd-lib)
* [libb64](https://github.com/libb64/libb64)
* [pico-telnetd](https://github.com/tjko/pico-telnetd)
* [pico-1wire-lib](https://github.com/tjko/pico-1wire-lib)
* [pico-sensor-lib](https://github.com/tjko/pico-sensor-lib)
* [wolfSSL](https://github.com/wolfSSL/wolfssl)
* [wolfSSH](https://github.com/wolfSSL/wolfssh)
* [pico-sshd](https://github.com/tjko/pico-sshd)

##### Install Pico SDK
Pico SDK must be installed working before you can compile fanpico.

Instructions on installing Pico SDK see: [Getting started with Raspberry Pi Pico](https://datasheets.raspberrypi.com/pico/getting-started-with-pico.pdf)

(Make sure PICO_SDK_PATH environment variable is set)

##### Downloading sources

Create some directory for building fanpico ('src' used in this example):
```
$ mkdir src
$ cd src
$ git clone https://github.com/tjko/fanpico.git
$ git submodule update --init --recursive
```

##### Building fanpico firmware

To build fanpico firmware, first create a build directory:
```
$ cd fanpico
$ mkdir build
```

Select which board to build firmware for (default is "0804") and which Pico is to be used (default is "pico"):
```
$ cd build
$ cmake -DFANPICO_BOARD=0804D -DPICO_BOARD=pico_w ..
```

Then compile fanpico:
```
$ make -j
```

After successful compile you should see firmware binary in the build directory:
subdirectory:

```
$ ls *.uf2
fanpico.uf2
```

If you have picotool installed you can check the firmware image information:
```
$ picotool info -a fanpico.uf2
File fanpico.uf2 family ID 'rp2040':

Program Information
 name:              fanpico
 version:           1.7.6
 web site:          https://kokkonen.net/fanpico/
 description:       FanPico-0804D - Smart PWM Fan Controller
 features:          USB stdin / stdout
 boot settings:     bootdelay = 0
                    safemode = 0
 binary start:      0x10000000
 binary end:        0x1012edc0
 embedded drive:    0x101c0000-0x10200000 (256K): littlefs

Fixed Pin Information
 0:                 TX (Serial) / MISO (SPI)
 1:                 RX (Serial) / CS (SPI)
 2:                 SDA (I2C) / SCK (SPI)
 3:                 SCL (I2C) / MOSI (SPI)
 4:                 Fan1 PWM signal (output)
 5:                 Fan2 PWM signal (output)
 6:                 Fan3 PWM signal (output)
 7:                 Fan4 PWM signal (output)
 8:                 Fan5 PWM signal (output)
 9:                 Fan6 PWM signal (output)
 10:                Fan7 PWM signal (output)
 11:                Fan8 PWM signal (output)
 12:                MB Fan1 tacho signal (output)
 13:                MB Fan1 PWM signal (input)
 14:                MB Fan2 tacho signal (output)
 15:                MB Fan2 PWM signal (input)
 16:                MB Fan3 tacho signal (output)
 17:                MB Fan3 PWM signal (input)
 18:                MB Fan4 tacho signal (output)
 19:                MB Fan4 PWM signal (input)
 20:                Multiplexer S2 (output)
 21:                Multiplexer S1 (output)
 22:                Multiplexer S0 (output)
 26:                Multiplexer A [tacho signal] (input)
 27:                Temperature Sensor1 (input)
 28:                Temperature Sensor2 (input)

Build Information
 sdk version:       2.1.1
 pico_board:        pico_w
 boot2_name:        boot2_w25q080
 build date:        Jul 10 2025
 build attributes:  Release

Metadata Blocks
 none
```
