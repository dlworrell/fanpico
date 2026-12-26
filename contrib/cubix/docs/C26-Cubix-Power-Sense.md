# C26: isolated "is the Cubix on?" input

CUBIX four-K80 cooling controller, iteration C26. Draft, 2026-12-26.
Board 0400Z_K80 rev B and firmware. Nothing built or measured.

## Why

The cutoff on J4 can open its relay, but a relay can fail closed, and rev A
could not tell. The controller now has a signal that comes from the Cubix
itself.

## How it works

```
Cubix 12 V --fuse-- J5 -- R67 1k --+
                                   LED inside U35 (TLP290)  ~5 mA
Cubix 0 V ---------- J5 -- R68 1k --+
                  - - - isolation, light only - - -
3.3 V -- R69 10k --+-- TP15 (low = Cubix on) -- CUBIX ON LED (D24)
                   +-- Q3 -- R71 10k -- fault ladder, GP27
```

U35 is an LED and a light sensor sealed in one part. Room light, dust and
movement can't change what it sees, unlike a separate LED and sensor. It
has two LEDs back to back, so J5 works either way round.

There was no free GPIO, so the signal shares the GP27 fault ladder. The
ladder now has eight levels:

| Reading, fraction of 3.3 V | No fault | Fans | Input | Both |
|---|---|---|---|---|
| Cubix on | 0.909 | 0.525 | 0.666 | 0.434 |
| Cubix off | 0.769 | 0.476 | 0.588 | 0.399 |

## Firmware

`SYS:CUBIX?` answers:

| Answer | Meaning |
|---|---|
| `ON` | 12 V is present |
| `OFF` | No 12 V now, and it has been seen since the controller started |
| `OFF,UNPROVEN` | No 12 V, and none seen since the controller started. The sense wire may be loose |
| `UNKNOWN` | Not read yet, a wiring fault on the ladder, or a board without the input |

Changes are logged. "Cubix off" is never a fault and never changes the fans.
`FAULT_LADDER_R_SENSE` in the board header turns the input on. Boards
without it behave as before.

## Limits

- **`OFF` is not permission to touch anything.** Unplug the mains lead first.
  12 V can be off while mains or standby power is still live.
- A wire that comes loose while the Cubix runs reads `OFF`.
- An input below about 2 V reads as off, so a slowly falling supply can still
  be above 0 V.
- 12 V only. Do not connect 24 V, a fan header or mains.
- It reports a stuck relay. It can't open one. SAFE-01 still needs a second break.

## Wiring

Tap a spare 12 V lead of the Cubix supply, not a K80 lead or a fan header. Put a
small inline fuse (100 mA to 500 mA) next to the tap, so a pinched wire can't
short the Cubix supply. Which spare lead exists is not known yet: look inside
the Cubix first. The two wires go to J5 only and never join the controller's
ground. This is the one exception to rule 2 of C25.

## Tests

`fault_ladder_test.c` checks all eight levels at the resistor, supply and ADC
corners. `fault_ladder_sim.c` runs the real `src/fault_ladder.c` with and
without the input: on, off, off since boot, faults while off, and a power
change that must not raise or clear a fault.
