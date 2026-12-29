# C07: Status line for the K80 test kit's guard

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

CUBIX four-K80 cooling controller, iteration C07. Draft, 2026-12-11.
**Not flashed or built into hardware.** SAFE-01 (the independent power
cutoff) is still required: this line feeds a software guard on the host,
which is an extra margin, not a substitute.

## What the guard expects

llm.asm's `scripts/k80/guard.sh` reads the controller's USB serial port
(`fan_serial` in `GATE.TXT`):

- A line that starts with `OK` must arrive at least every
  `fan_heartbeat_s` seconds (1 to 60, default 5), or the guard switches
  the machine off.
- One line that starts with `FAULT` switches it off at once. The guard
  latches it.
- `kit.sh` waits up to twice `fan_heartbeat_s` for the first `OK` before
  it loads the NVIDIA driver.

Other lines are ignored. Nothing else the firmware prints on its own
starts with `OK` or `FAULT`: log lines start with `[`. The one bare `OK`
in the firmware is printed only after a typed SSH key command, on the same
line as "Generating ... key...".

## The change

K80 profiles only (`CUBIX_K80_PROFILE`). Stock builds are unchanged: their
object code is identical to upstream (148/148 objects for the Pico 2,
552/552 for the Pico 2 W).

Every 500 ms, core0 prints one line:

| Line | When |
|---|---|
| `OK fans 23000,23010,23020,23030 rpm; 8 probes fresh; buses OK` | Every check passes |
| `WAIT <reasons>` | A check fails during the first 15 s after boot (fans spinning up, first probe reads) |
| `WARN <reasons>` | A check has failed for less than 3 s |
| `FAULT <reasons>` | A check has failed for 3 s, or an eFuse fault is latched (at once, even during start-up). Latched: repeated until `SYS:FAULTS:CLEAR` or a reboot |

The checks:

| Check | Fails when |
|---|---|
| core1 alive | The state core1 publishes is more than 2 s old (core1 stalled: no new tach, temperature or fan-output data) |
| eFuse (C13) | Any eFuse fault is latched |
| 1-Wire buses (C16) | Any bus is not `OK` (`EMPTY`, `PARASITE`, `ERROR`, `JOINED`) |
| Probes | Fewer than `K80_STATUS_MIN_PROBES` (1) probes bound, or a bound probe is missing from its bus, never read, or older than its vsensor `timeout` (10 s if none is set) |
| Fans | A populated fan (`K80_STATUS_FANS`, fans 1–4) is commanded below 90%, or its tach reads below 15,000 or above 28,000 rpm |

The thresholds are in `src/k80_status.h` and can be set per board. The
fan limits come from the Delta FFB0412UHN-SP4Z (23,000 rpm +/-8% at 100%,
12,000 at 50%), chosen on December 25, 2026 in place of the FFB0412VN-00.

| File | What |
|---|---|
| `src/k80_status.c`, `.h` (new) | The decision: checks, grace period, debounce, latch, line text. Plain C, no SDK, so the host test runs it as is |
| `src/fanpico.c` | Core0 fills in the inputs from the shared state, the configuration and the 1-Wire buses, and prints the line every 500 ms. Core1 stamps the state it publishes |
| `src/fanpico.h` | The core1 timestamp in the state, and `k80_status_request_clear()` |
| `src/command.c` | `SYS:FAULTS:CLEAR` also clears a latched `FAULT` line |
| `CMakeLists.txt` | Builds `k80_status.c` (empty outside the K80 profiles) |

## What it means for the kit

- **Bind the probes first.** The default configuration has no probe bound
  (all vsensors `manual`), so the controller sends `FAULT 0 probes bound,
  1 needed` and the kit never loads the driver. That is deliberate: bind
  each card's probes to their vsensors (`mode onewire`, ROM ID, `timeout`)
  before running the kit.
- **All four 1-Wire buses must be `OK`**, so all four cards' probe
  harnesses must be plugged in.
- **The first `OK` comes about 6 s after boot** in the test (fans at speed
  after about 2 s, first probe read after about 5.5 s). That is within
  `kit.sh`'s wait with the default `fan_heartbeat_s=5` (10 s). With
  `fan_heartbeat_s` of 3 or less, the kit may give up before the first
  `OK`; that only stops the kit.
- **With `fan_heartbeat_s` below 4**, a fan that stops trips the guard on
  the missing `OK` lines before the `FAULT` line arrives (`OK` stops at
  once, `FAULT` follows 3 s later). It trips either way; only the reason
  in `GUARD-TRIP.TXT` differs.
- **During the first 15 s** a failing check gives `WAIT`, not `FAULT`, so a
  fault in that window trips the guard through the missing `OK` lines.
- **The console** gets two lines a second. Use `SYS:FAULTS?` and the
  other commands as before; while the kit runs, nothing else should write
  to the port.

## Tests

### `k80_status_test.sh`: 28 checks

**Unit (22).** The real `src/k80_status.c` on simulated time, in 500 ms
steps:
- the healthy line;
- the boot sequence: `WAIT` only, first `OK` at 5.5 s, then `OK` on every
  line;
- fan2 stopping: 6 `WARN` lines, `FAULT fan2 0 rpm` at 3 s, no `OK` after
  the stop, still latched after the fan recovers;
- `SYS:FAULTS:CLEAR` with the fault gone (`OK` at once) and still present
  (`FAULT` again after 3 s);
- a 1 s tach glitch: `WARN`, then `OK`, no `FAULT`;
- an eFuse fault during start-up: `FAULT` at once;
- a 1-Wire bus `EMPTY`;
- a probe missing, a probe stale, no probe bound;
- a fan at 50%, a tach at 40,000 rpm;
- core1 stalling;
- unpopulated outputs ignored;
- everything failing at once: one line, safely cut to length.

**Firmware glue (3, text checks).** Core0 sends the line every
`K80_STATUS_PERIOD_MS`, core1 stamps its state, `SYS:FAULTS:CLEAR` is
hooked. The host test cannot run the glue itself.

**The real guard (3).** With `K80_GUARD` set to llm.asm's
`scripts/k80/guard.sh`, the guard runs as `kit.sh` runs it: the fan
reader on a pipe, the first `OK` awaited, then the watch loop with
`fan_heartbeat_s=5` and a stub `nvidia-smi`. The controller's lines are
sent in real time with CRLF, as the Pico's USB console sends them.

| Run | Result |
|---|---|
| Healthy controller | No trip; the guard keeps running |
| Fan2 stops after start-up | Trip: `fan controller: FAULT fan2 0 rpm` |
| Controller hangs (port open, silent) | Trip: `no OK line from the fan controller for more than 5 s` |

**Mutation checks** (each change made to a copy of `src/`, tests run): 17
of 17 caught.

| Mutation | Failed checks |
|---|---|
| FAULT not latched | 3 |
| No grace period | 7 |
| No debounce (FAULT at once) | 4 |
| eFuse fault not immediate | 3 |
| 1-Wire bus status ignored | 2 |
| Minimum probe count ignored | 2 |
| Stale probes accepted | 4 |
| Populated-fan mask ignored | 2 |
| Commanded duty not checked | 2 |
| No upper rpm limit | 2 |
| core1 age ignored | 3 |
| `k80_status_clear()` does not clear | 3 |
| `OK` line prefix changed (`Ok`) | 7, including the real guard |
| `FAULT` line prefix changed (`Fault`) | 15, including the real guard |
| Core0 never sends the line | 1 |
| Core1 does not stamp its state | 1 |
| `SYS:FAULTS:CLEAR` not hooked | 1 |

### Builds and `run_tests.sh`

| Build | Result |
|---|---|
| `0400Z_K80` (RP2350-Zero) | 0 warnings; text 907,012 bytes (+3,624 over C06), bss 120,972 (+232) |
| `0804D_K80` (Pico 2) | 0 warnings; text 325,276 (+2,528), bss 35,108 (+232) |
| Stock 0804D, Pico 2 and Pico 2 W | 0 warnings; object code identical to upstream |

`run_tests.sh` gained step 14. Result, with `K80_GUARD` set: exit code 0,
265 "ok" lines.

## Not tested, and limits

- **No hardware.** Not run on a real controller, USB port, fans, probes or
  eFuses. The glue in `fanpico.c` is compile-checked and text-checked
  only.
- **The thresholds are first values**: 15,000 rpm minimum, 90% minimum
  duty, 3 s debounce, 15 s grace. Set them from the bench: measured fan
  speed at 100%, spin-up time, and how long the first probe read takes.
- **The `0804D_K80` profile has one 1-Wire bus**, so it has no per-bus
  check; the probe checks still apply.
- **A typed command** whose reply starts with `OK` or `FAULT` (for
  example a name set to "OK...") would be read by the guard. Nobody should
  type on the port while the kit runs.
- **llm.asm's kit README** still says "an RP2040 with USB CDC"; the
  0400Z_K80 uses an RP2350. It is unchanged here (a different repository).

## Next

Still open: the GP26 heartbeat, SAFE-01, the module BOM row and power
check, and the hardware items in the session log.
