# FANPICO-0400Z_K80 PCB (rev B, draft)

Four-fan carrier for four Tesla K80 cards in a Cubix expander.
PCB size: 100 mm x 100 mm, 4 layers.

**This board has never been built, powered or tested.** Rev B adds the isolated
"Cubix power" input, J5. Do not order from rev A files. The checks so far are
KiCad's electrical and design rules, a pin-by-pin comparison of the schematic netlist
with `tools/design.py`, and reading each chip's datasheet. See
"What is not proven" before ordering or connecting anything.
For a comparison with the other Fanpico boards and the grounding/PPP design
rationale, see the [main project README](../../README.md).

![PCB render](board.png)

## Files

| File | What it is |
|---|---|
| `kicad/` | KiCad 9 project, with its own symbol and footprint library |
| `schematic.pdf` | Schematic on one A1 sheet |
| `bom.csv` | Full parts list, including hand-fitted parts |
| `kerbers/*-gerbers.zip` | Gerber and drill files |
| `kerbers/*-bom-jlcpcb.csv`, `*-cpl.csv` | Assembly parts list and placement |
| `pcbway/` | The same board for PCBWay: turnkey parts list, placement file, assembly and test instructions |
| `tools/` | Scripts that generate all of the above from `design.py` |

## Fabrication

| Setting | Value |
|---|---|
| Layers, thickness | 4, 1.6 mm |
| Copper | Outer **2 oz** (the 12 V path relies on it), inner 1 oz |
| Finish | ENIG |
| Colours | Red solder mask, white silkscreen |
| Smallest hole, track, gap | 0.3 mm, 0.24 mm pad width, 0.2 mm |

Do not swap the footprint of U1 for a standard QFN-24. The TPS259824O has two
separate thermal pads, 12 V input and ground. A single-pad footprint shorts them.

In the assembler's placement preview, check pin 1 and rotation of every IC,
diode, LED, transistor and polarised capacitor. The rotations in the placement
file are KiCad's and have not been compared with the assembler's library.

## Ordering from PCBWay

Upload the Gerber zip, then all three files in `pcbway/`. Quote page settings:

- 100 x 100 mm, 4 layers, FR-4, 1.6 mm, 8/8 mil, 0.3 mm hole, tenting vias
- Immersion gold (ENIG), **finished copper 2 oz**, inner copper 1 oz
- **Red** solder mask, white silkscreen
- Quantity 5, all 5 assembled
- Assembly: Turnkey, single pieces, top side, function test **Yes**, firmware loading **No**
- 54 unique parts, 171 SMD parts, 15 through-hole parts
- Workmanship: ask for **IPC-A-610 Class 3** on the assembly, confirmed in writing. The bare board stays Class 2.
  Class 3 covers how well the board is put together. It does not certify the design
- Accept substitutes: No. The parts list says which lines may change

In this version PCBWay also fits U2, U4, U5 and J3. Before paying, confirm in the
quote that they can buy all three modules and run the attached test.

The test needs no firmware. A signal generator on TP10 stands in for the missing
heartbeat. It proves the circuit, not the firmware, fans, probes, LCD or SSR.

## Fit by hand

With the JLCPCB files, these are left for you:

- U4 Waveshare RP2350-Zero and U5 Seeed XIAO ESP32C3, on 2.54 mm headers
- U2 Pololu D36V28F5, **or** U3 RECOM R-78E5.0-1.0. Never both.
- J3, 1x9 socket for the LCD

## Connectors

| Ref | Pins |
|---|---|
| J1 | 1: +12 V in, 2: ground |
| J11 to J14 | Fans 1 to 4, standard order. 1: ground, 2: +12 V, 3: tach, 4: PWM |
| J21 to J24 | Probes for K80-1 to K80-4. 1: ground, 2: data, 3: +3.3 V |
| J3 | LCD. 1: +3.3 V, 2: ground, 3: CS, 4: reset, 5: DC, 6: MOSI, 7: SCK, 8: backlight, 9: unused |
| J5 | Cubix 12 V sense, isolated. Two wires, either way round. **12 V only** |
| J4 | Panel. 1: SSR +, 2: SSR -, 3: rearm button, 4: ground |

Pins follow `src/boards/0400Z_K80.h`, plus the cutoff heartbeat on GP26.

## Cubix power sense (J5)

A spare 12 V lead from the Cubix lights the LED inside an optocoupler (U35) through
R67 and R68, about 5 mA. Only light crosses to the controller side, so the Cubix and
this board stay electrically separate. No copper of the controller side comes within
1.5 mm of the Cubix side on any layer, and a KiCad rule enforces 1.2 mm.

- With 12 V present, the red CUBIX ON LED (D24) lights and TP15 is low. No firmware is needed.
- With 12 V absent, Q3 adds a fourth branch to the GP27 fault ladder. Firmware reads it with
  `SYS:CUBIX?`: `ON`, `OFF`, `OFF,UNPROVEN` or `UNKNOWN`.
- CUBIX ON and TRIPPED lit together mean the cutoff was told to open but the Cubix still
  has power, for example because the relay stuck.
- **It is an indication, not permission to touch anything.** A loose sense wire also reads
  as off. `OFF,UNPROVEN` means no 12 V has been seen since start-up. A wire that comes
  loose later still reads `OFF`. The Cubix can have live mains or standby power with its 12 V off.
- Put a small fuse in the sense lead, close to where it taps the Cubix. See
  `contrib/cubix/docs/C26-Cubix-Power-Sense.md`.
- Rev B needs firmware with `FAULT_LADDER_R_SENSE`. Older firmware reports a wiring fault
  when the Cubix is off.

## Differences from the earlier notes

- The TPS3823 watchdog disables itself if its input floats, which is what a dead
  controller does. R58 (1 k to ground) keeps it active.
- The watchdog is the "A" version. Per TI, the plain version can hold itself in
  reset if the heartbeat arrives while reset is active.
- Fault lines reach the watchdog's manual reset through two BAT54A diode pairs.
  The GP27 ladder voltage never falls far enough to trip it directly.
- Buffer inputs idle at about 3.4 V, so a dead controller gives full fan speed
  without putting 5 V on an RP2350 pin.
- The 1-Wire buses stay separate. There are no jumpers joining them.
- A fault on any fan, the 12 V input, a probe supply or the SSR supply opens the
  cutoff. It stays open until someone presses rearm.

## What is not proven

1. Nothing here has been measured, including fan start-up current, trip points
   and temperatures.
2. Donovan's GP26 10 Hz heartbeat source is now present in
   [src/heartbeat_0400z.c](../../src/heartbeat_0400z.c) and
   [src/heartbeat_0400z.h](../../src/heartbeat_0400z.h). PR #5 integrated it
   into the dedicated CMake target and core0 polling loop. The current
   source uses the C07 health decision and the latest GP27 ladder reading
   to inhibit GP26 on faults. Host regression evidence is available; target
   build and physical watchdog/cutoff verification remain required before
   the cutoff may be relied upon. See the
   [GP26 review](../../contrib/cubix/docs/REV-B-GP26-RECONCILIATION.md).
3. A single SSR can fail shorted. J5 can now show that the Cubix still has power,
   but the board has no second way to switch it off.
4. The review's hold on assembling this board has not been lifted.
5. The watchdog keeps retrying, so pressing rearm with a dead controller can close
   the cutoff for up to about 2.5 seconds before it opens again.
6. The mains side is outside this board and needs a qualified person.

## Rebuilding

Change parts and nets in `tools/design.py`, and placement or copper rules in
`tools/gen_pcb.py`. The schematic and board are generated, so edits made only in
KiCad are lost at the next rebuild.

    cd tools
    python3 gen_sch.py && python3 check_net.py
    python3 gen_pcb.py place      # writes /tmp/k80/board.dsn
    # route board.dsn with Freerouting 1.9 to /tmp/k80/board.ses
    python3 gen_pcb.py finish
    # anything unrouted: gen_pcb.py again, route once more, gen_pcb.py finish
    python3 export.py

`place` starts the board again and discards routing.
