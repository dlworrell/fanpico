# CUBIX: C16 per-card 1-Wire firmware

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

**Prepared by Claude · December 11, 2026 · Firmware draft, built and host-tested, never flashed**

C16 makes the `0400Z_K80` firmware read **four separate 1-Wire buses**, one per K80, on GP12–GP15. A fault on one card's probe wiring now silences only that card's two probes, not all eight. This is the firmware side of Em's case C01. C15 did the wiring side.

- The code is on the fanpico development branch `claude/cubix-k80-development` and in `CLAUDE-CUBIX-C16-per-card-1-wire-DRAFT.patch` (this folder), which applies after the C03, C13, C14 and C15 commits.
- No existing Dropbox file was changed.

Em's hold still stands. SAFE-01 (the independent cutoff) is still required.

> **Before flashing C16: open the three interim solder jumpers from C15.** With them closed, buses 2–4 are wired to GP12. C16 detects this, reports those buses as **JOINED** and does not read them. Cards 3 and 4 still read if their jumpers are open.

---

## How it behaves

- **Fixed slots per card.** Each bus owns two sensor slots:

  | Bus | GPIO | Card | Slots |
  |---|---|---|---|
  | 1 | GP12 | K80-1 | 1–2 |
  | 2 | GP13 | K80-2 | 3–4 |
  | 3 | GP14 | K80-3 | 5–6 |
  | 4 | GP15 | K80-4 | 7–8 |

  A fault on one bus never shifts another card's probes to different slots. A slot whose probe changes is invalidated, so an old reading can never be credited to a new probe.
- **A bus fault stays on that bus.** Each bus is set aside on its own if:
  - it doesn't answer at all (shorted, open or unplugged): **EMPTY**;
  - a device on it asks for parasite power: **PARASITE**. Probes must be 3-wire powered, and this often signals a counterfeit (C15);
  - a command fails: **ERROR**;
  - it shares a probe with another bus: **JOINED**.

  The other buses keep being read. A set-aside card's probes stop updating, so the existing C03 rule applies: after the vsensor timeout they report the default temperature (set high, e.g. 100 °C), and the fans go to full speed. A missing reading is never treated as cold.
- **Recovery without a reboot.** A bus is searched again at the start of the next 15-second cycle when any of these is true:
  - it isn't OK;
  - it has fewer than two probes;
  - any read on it failed.

  A repaired harness or a replaced probe is picked up automatically.
- **Pins are never left driving.** The 1-Wire library leaves a pin driven high after each write. C16 returns every bus pin to input after each library call, so two buses wired together can't fight each other.
- **New query:** `SYS:ONEWIRE:BUSES?` prints one line per bus: `<bus>,<gpio>,<status>,<probes found>,<failures>`. For example, `2,13,EMPTY,0,0` means nothing answers on card 2's bus. The existing `SYS:ONEWIRE:SENSORS?` still lists the probes by slot.
- **A fix carried along:** the vsensor lookup used to stop at the first empty slot. With fixed slots, a missing probe on card 1 would have hidden cards 2–4. The lookup now skips empty slots.
- **Stock boards are untouched.** Only a board that sets `ONEWIRE_BUS_COUNT` above 1 uses the new code. Every other board keeps the original single-bus code, which compiles to identical machine code.

**Timing:** each cycle starts conversions on all healthy buses, waits 1 s, then reads the 8 slots 100 ms apart, then waits 15 s. The same pacing as before.

## Verification (all here; nothing flashed, no hardware touched)

| Check | Result |
|---|---|
| `0400Z_K80`, `PICO_BOARD=waveshare_rp2350_zero` | Builds, **0 warnings**. Text 287,084 bytes (C14 was 283,752; the new bus code is about 4.2 KB). UF2 SHA-256 `75f1f083…2b992f8d` |
| `picotool info -p` | GP12–GP15 declared as "1-Wire bus 1–4 (card N probes)". Every pin has one owner |
| Stock `0804D`, `pico2` | Still identical code in `onewire.c`, `sensors.c`, `command.c`, `bi_decl.c` and `fanpico.c`. Text 315,868 bytes; the new file compiles to nothing |
| `0804D_K80` | Builds, 0 warnings, same size as before (one bus, original code) |
| **Four-bus simulation** (`contrib/cubix/onewire_sim.c`) | Compiles the **real** `onewire_multi.c` against a simulated 1-Wire library with four card buses. **34 of 34 steps pass.** See below |
| The simulation can fail | Three deliberate breakages are each caught: the lookup stopping at an empty slot (1 failure), pins not released (3), joined-bus detection removed (2) |
| Earlier host tests | Still pass: fault ladder (192 corner checks, 15 steps) and the pin map (19 pins; now also checks 4 buses) |

**What the simulation covers:**
- Boot with eight probes: they land in the right slots, and no pin is left driven.
- A shorted card-1 bus: ERROR on cycle 1, EMPTY on cycle 2, cards 2–4 read throughout.
- Repair: card 1 recovers.
- A parasite-powered probe at power-up: that bus set aside, the others read.
- A failed conversion: that bus stale but keeping its probes, then recovering.
- A failed read: only that card stale.
- A dead probe: a rescan empties its slot.
- A replacement probe: it takes the free slot.
- Three probes on one bus: only the first two used, and the next card's slots untouched.
- Jumpers still closed: buses 1 and 2 JOINED and not read, cards 3–4 read, recovery once the jumpers are opened.
- 1-Wire disabled in the config.

To rerun: `contrib/cubix/run_tests.sh` (needs only a C compiler).

## Bench checks once a board exists (low energy, no K80s)

1. Open the three solder jumpers. With two probes on each card harness, `SYS:ONEWIRE:BUSES?` should show four lines of `OK,2,0`.
2. Unplug card 2's harness. Within two cycles (about 35 s), bus 2 should read `EMPTY`, and cards 1, 3 and 4 should keep updating in `SYS:ONEWIRE:SENSORS?`.
3. Plug it back in: bus 2 returns to `OK` on the next cycle.
4. Short card 3's data line to ground through a switch: same result as step 2, for card 3 only.
5. Close one solder jumper: the two buses it joins should show `JOINED`.
6. Bind each probe's ROM ID to its vsensor (`SYS:VSENSOR<n>:SOURCE ONEWIRE,<rom>`), with the vsensor default temperature set high. Confirm that unplugging a card drives its vsensors to the default after the timeout.

## Not in C16

- **C06:** the 0% fan duty at boot.
- **C07:** the `OK`/`FAULT` line to the kit guard. It should also report FAULT when any bus is not OK.
- The GP26 supply monitor, the GP28 heartbeat, and the RGB LED.
- Drawing the carrier schematic.
