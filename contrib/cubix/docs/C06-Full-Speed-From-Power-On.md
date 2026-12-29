# C06: Fans at full speed from power-on

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C06. Draft, 2026-12-11.
**Not flashed or built into hardware.** SAFE-01 (the independent power
cutoff) is still required and is not affected by anything here.

## The problem

The Delta fans on this controller **stop** at 0% PWM duty and run at full
speed on an open PWM wire. Upstream fanpico writes 0% to every fan output
during start-up:

1. `presetup_pwm_outputs()` drives the PWM pins high (100%) early in
   `setup()`. Good.
2. Later, `setup_pwm_outputs()` hands each pin to its PWM slice **before**
   setting the slice up. A fresh slice has a compare value of 0, so the
   pin drops to 0% at once.
3. `setup()` then writes 0% to every fan.
4. The fans stay at 0% until core1's first `update_outputs()` applies the
   configuration: after the 1-Wire set-up, the core1 start and the first
   sensor reads.

The K80 profiles' configuration already fixes the fans at 100% (C03), but
that only takes effect at step 4. The board's pull-ups (PROT-04) cover a
blank, resetting or bootloader-mode chip, but they cannot help while the
firmware drives the pin low.

## The change

All of it is behind `#if CUBIX_K80_PROFILE`, so it applies to `0400Z_K80`
and `0804D_K80` only. Stock builds are unchanged: their object code is
identical to upstream (148/148 objects for the Pico 2, 552/552 for the
Pico 2 W).

| Where | Change |
|---|---|
| `pwm.c`, `setup_pwm_outputs()` | Set the slice up first: `pwm_init()` stopped, both channels at 100% (`top + 1`), start it, wait two PWM periods (80 µs) so the double-buffered compare value is in effect, and only then give the pins to the slice |
| `pwm.c`, `boot_pwm_outputs()` (new) | `setup_pwm_outputs()`, `setup_pwm_inputs()`, then `FAN_BOOT_DUTY` (100%) to every fan instead of 0% |
| `pwm.c`, `presetup_pwm_outputs()` | Set the output latch high before enabling the pin driver. `gpio_init()` leaves the latch at 0, so the old order drove a short low pulse (a few CPU cycles per pin) |
| `fanpico.c`, `setup()` | Calls `boot_pwm_outputs()` |
| `fanpico.c`, `clear_state()` | The reported fan duty starts at `FAN_BOOT_DUTY`, matching the outputs. With the K80 default (fixed 100%), `update_outputs()` then sees no change and writes nothing |
| `fanpico.h` | `FAN_BOOT_DUTY` (100%) and the `boot_pwm_outputs()` prototype |

The configuration still has full control once core1 runs: a configuration
that asks for less than 100% is written at the first `update_outputs()`.

## Tests

### `pwm_boot_test.sh`: 21 checks

It runs the real `src/pwm.c`, built for each profile, on a model of the
RP2350's GPIO and PWM hardware. After every hardware call, the model
records each fan output's duty cycle. Where the datasheet leaves room,
the model takes the worst case:
- a new compare value takes effect only at the next counter wrap, even
  while the slice is stopped;
- a stopped slice outputs high only if its compare value is above its
  counter;
- an undriven pin reads as 100% (the board pull-up).

| Profile | Checks |
|---|---|
| `0400Z_K80`, `0804D_K80` (8 each) | 100% after reset and after `presetup_pwm_outputs()` with no low pulse; no fan below 100% at any moment through `boot_pwm_outputs()` and 2 s of waiting for core1; afterwards every pin on its running slice at 25 kHz; the configuration still sets 40% when asked; the K80 default configuration asks for exactly `FAN_BOOT_DUTY` |
| Stock `0804D` (3) | 100% after reset; the unchanged code still has the short low pulse, then drops to 0% in `setup_pwm_outputs()` (this shows the model finds the dip C06 removes) |
| Source (2) | `setup()` calls `boot_pwm_outputs()`, and `clear_state()` starts at `FAN_BOOT_DUTY`, both under the K80 guard |

The last two are text checks of `fanpico.c`: the model cannot run
`setup()` or `clear_state()`, which need the whole firmware.

**Mutation checks** (each change made to a copy of `src/`, test run):

| Mutation | Failed checks |
|---|---|
| No wait before handing the pins to the slice | 2 |
| Pins handed to the slice before it is set up (the stock order) | 2 |
| Slice started without the 100% level | 2 |
| Boot write back to 0% | 2 |
| `presetup_pwm_outputs()` back to the stock order | 3 |
| `FAN_BOOT_DUTY` set to 0 | 4 |
| `setup()` back to the stock sequence | 1 |
| `clear_state()` back to 0 | 1 |

### Builds and `run_tests.sh`

| Build | Result |
|---|---|
| `0400Z_K80` (RP2350-Zero) | 0 warnings; text 903,388 bytes (+432 over C24), bss 120,740 (unchanged) |
| `0804D_K80` (Pico 2) | 0 warnings |
| Stock 0804D, Pico 2 and Pico 2 W | 0 warnings; object code identical to upstream |

`run_tests.sh` gained step 13. Result: exit code 0, 237 "ok" lines.

## Not tested, and limits

- **No hardware.** The exit check from the design review still stands:
  put a scope on a fan PWM line from power-on, through reset, BOOTSEL and
  a blank board, on the real module, and watch the fan's speed too.
- **The model is a model.** It follows the datasheet's behaviour, taking
  the worst case where the datasheet leaves room, but it is not the chip.
- **Before the firmware runs** (reset, BOOTSEL, a blank or dead chip), the
  fans rely on the board's pull-ups (PROT-04). That is hardware, unchanged
  here.
- **A watchdog reboot** takes the same path, so it is covered by the same
  code; it was not run separately.
- **Start-up current:** all fans now start at full speed together, as they
  already did on power-up through the pull-ups. The supply and eFuse
  budget (C17) must allow it; fan start-up current is still an open item.

## Next

Still open: C07 (`OK`/`FAULT` line), the GP26 heartbeat, SAFE-01, the
module BOM row and power check, and the hardware items in the session log.
