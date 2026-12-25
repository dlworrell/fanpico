# FANPICO-0400Z_K80 PCB (rev A, draft)

Four-fan carrier for four Tesla K80 cards in a Cubix expander.
PCB size: 100 mm x 100 mm, 4 layers.

**This board has never been built, powered or tested.** The checks so far are
KiCad's electrical and design rules, a pin-by-pin comparison of the schematic netlist
with `tools/design.py`, and reading each chip's datasheet. See
"What is not proven" before ordering or connecting anything.

![PCB render](board.png)

## Files

| File | What it is |
|---|---|
| `kicad/` | KiCad 9 project, with its own symbol and footprint library |
| `schematic.pdf` | Schematic on one A1 sheet |
| `bom.csv` | Full parts list, including hand-fitted parts |
| `kerbers/*-gerbers.zip` | Gerber and drill files |
| `kerbers/*-bom-jlcpcb.csv`, `*-cpl.csv` | Assembly parts list and placement |
| `tools/` | Scripts that generate all of the above from `design.py` |

## Fabrication

| Setting | Value |
|---|---|
| Layers, thickness | 4, 1.6 mm |
| Outer copper | **2 oz** (the 12 V path relies on it) |
| Finish | ENIG |
| Smallest hole, track, gap | 0.3 mm, 0.24 mm pad width, 0.2 mm |

Do not swap the footprint of U1 for a standard QFN-24. The TPS259824O has two
separate thermal pads, 12 V input and ground. A single-pad footprint shorts them.

In the assembler's placement preview, check pin 1 and rotation of every IC,
diode, LED, transistor and polarised capacitor. The rotations in the placement
file are KiCad's and have not been compared with the assembler's library.

## Fit by hand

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
| J4 | Panel. 1: SSR +, 2: SSR -, 3: rearm button, 4: ground |

Pins follow `src/boards/0400Z_K80.h`, plus the cutoff heartbeat on GP26.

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
2. The heartbeat on GP26 is not in the firmware. Until it is, the cutoff can
   never arm, so the expander stays off if its mains runs through the SSR.
3. A single SSR can fail shorted, and the board cannot tell. The fault review
   asks for an independent way to confirm that power is off.
4. The review's hold on assembling this board has not been lifted.
5. The mains side is outside this board and needs a qualified person.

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
