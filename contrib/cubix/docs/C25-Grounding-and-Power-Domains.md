# C25: grounding and power domains

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C25. Draft, 2026-12-11.
Documentation only: no firmware or hardware change. SAFE-01 (the
independent power cutoff) is still required.

## The rule: one ground reference, never two

There are three supplies:

| Supply | Powers | Ground |
|---|---|---|
| **A. Mac Pro 5,1** | The host and the PCIe host adapter | Mains earth |
| **B. Cubix (1,500 W)** | The four K80s and the Cubix's own fan | Mains earth, and joined to A through the PCIe expansion cable |
| **C. 12 V supply (PWR-03)** | The controller board: four fans, logic, LCD, probes, Wi-Fi module | **Floating:** DC− connected to nothing |

A and B are already one ground system. Their grounds meet in the PCIe
cable's many ground wires and in mains earth. Cubix designed for that,
and PCIe can't be isolated anyway, so **leave A–B alone.** Plug the Mac,
the Cubix and the 12 V supply into the same power strip, so the earths
sit at the same potential.

The controller board (C) gets **at most one** connection to that ground
system:

| Situation | The board's ground |
|---|---|
| USB to the Mac plugged in (flashing, setup) | USB: the Mac's ground, which is also the Cubix's ground |
| Normal running, USB unplugged, Wi-Fi in use | Floating. Nothing crosses between the board and A/B, so no reference is needed |

Because the supply's DC− floats, the fans' 10 A always returns to the
supply, never through USB or the chassis. This is the design already set
in C17 ("The 12 V supply replaces the USB isolator"). This note confirms
it against the full three-supply picture.

### Correction to advice given in chat (2026-12-11)

In chat, Claude suggested a bond wire from the 12 V supply's 0 V to the Cubix
DC ground, and buying a USB isolator if USB stays plugged in. **That is
withdrawn.** With a bond, plugging USB in closes a loop: supply →
bond → Cubix → PCIe cable → Mac → USB → board. C17's floating supply
never forms a loop, whether USB is plugged in or not, and needs no
isolator.

It also said a floating supply would make tach and 1-Wire readings noisy.
That only applies when signals cross between grounds. Here none do: the
fans, tach lines, 1-Wire buses, LCD and Wi-Fi module all share the
board's own ground.

## What must stay true

1. **The 12 V supply's DC− floats** (PWR-03, C17).
   - A two-prong (Class II) brick of 10 A or more, or a Mean Well
     LRS-150-12 in a proper enclosure.
   - Not a three-prong brick whose output negative is earthed (for
     example the GST160A12-R7B as sold).
   - **Check before use:** unplugged, there must be no continuity between
     DC− and the mains plug's earth pin.
   - 10 A is enough: the input eFuse limits the board to at most 8.05 A
     (C17), including fan start-up. (The chat suggested 15 A for
     start-up surges; the eFuse budget makes that unnecessary.) The
     12.5 A of the LRS-150-12 gives margin.
2. **No signal wire between the board and the Cubix electronics.** The
   0400Z_K80 has no motherboard fan inputs, and nothing is wired to the
   Cubix's fan headers (see the Cubix findings below).
   - One exception since rev B: the 12 V sense lead to J5, which ends at an
     optocoupler and never joins the board's ground (C26).
3. **Probes insulated from the heatsinks** (Kapton or thermal epoxy,
   C15), so a K80 heatsink or bracket is never a second ground path.
   1-Wire data and its ground run together in the same cable, per card
   (C16).
4. **Fans never grounded through the chassis.**
   - Each fan's power and return go to the board's fan connectors only.
   - Plastic fan frames are fine. If a metal frame or bracket touches
     the Cubix chassis, check that no fan wire is joined to it.
5. **The Wi-Fi module is powered from the board** (C18), with no other
   wire leaving the board, so the Wi-Fi link has no copper path to the
   Mac or the Cubix.
6. **SAFE-01** (not designed yet). Whatever it switches on the Cubix side
   must be driven through a relay coil or an optocoupler from the board
   side. The isolation gap keeps the board floating, and the cutoff keeps
   working even if a fault disturbs the grounds.

## CUBIX fan ports (findings from the owner's research)

- **The factory chassis fan stays on the Cubix.**
  - The 1,500 W Xpander Desktop Elite Gen 3 ships with one chassis fan.
  - Its manual lists configurations of one to four fans. It
    distinguishes NO FAN (not installed) from STOPPED (a fan fault).
  - For STOPPED it documents a flashing LCD backlight and full fan
    voltage, not a shutdown (Gen 3 desktop manual, pp. 2 and 6–8).
  - **Unused fan ports are fine. Unplugging the last stock fan is
    unverified.** A different Cubix model, a Gen 3 rackmount, flags a
    missing fan tach as an error, so don't assume this chassis ignores
    it.
- **The four K80 fans stay on the RP2350 controller,** on its own supply.
- **No dummy tach signal is needed** for spare Cubix ports.
- **Never wire a Cubix fan header to the controller.** Cubix documents
  voltage-based fan control, not a standard PWM output, so it is not a
  PWM source for the board. Such a wire would also break rule 2.
- **Optional check:** to learn what the chassis does with every header
  empty, do a brief cold start with **no GPUs installed**, then
  reconnect the stock fan before running the cards.

### The Cubix doesn't protect the K80s

With all K80 cooling on the controller, the Cubix's fan alarm watches
only its own chassis fan. It will never react to a K80 overheating. What
remains:

- the K80s' own thermal throttling and shutdown;
- the controller's fault handling (temperatures, tach, eFuse flags);
- **SAFE-01, the only protection independent of the controller.** This
  is one more reason it must not depend on the controller's firmware,
  supply or ground.

## Checks with a meter (at bring-up)

| Check | When | Expect |
|---|---|---|
| Continuity, 12 V supply DC− to its mains earth pin | Unplugged, before first use | **None** |
| Continuity, board ground to Cubix chassis | USB unplugged, everything off | **None** (shows no hidden path through probes or fan frames) |
| DC mV, board ground to Cubix chassis | USB plugged in, all four K80s under load | Under about 50 mV (USB ground and Cubix ground agree) |
| AC V, board ground to Cubix chassis | USB unplugged, running | A few tens of volts at most from the supply's filter leakage, at microamps. That's normal for a floating Class II supply, not a fault. |
| Tach readings and 1-Wire errors | Full load, USB unplugged | Steady, as with USB plugged in |

If the "no continuity" checks fail, find and remove the second path
before running the cards.

## Not done

- Nothing measured: no hardware yet.
- The all-headers-empty Cubix behaviour is unverified (optional check
  above).
- SAFE-01 is still undesigned and unpriced.

## Next

C21 (Wi-Fi module firmware). Still open: C06 (fans at 0% during boot),
C07 (`OK`/`FAULT` line), the GP26 heartbeat, SAFE-01, and the hardware
items in the session log.
