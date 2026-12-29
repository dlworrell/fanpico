# Rev B GP26 heartbeat reconciliation and review

**Status:** proposed source/documentation follow-up to merged PR #5. Prototype /
quote-only; this is not a powered-test, fabrication, release or safety approval.

## Scope and traceability

Reviewed the complete tracked tree at main commit
[`00d26aec`](https://github.com/dlworrell/fanpico/commit/00d26aecaf19f688ea9b095f916358cb4f1725ef)
(513 tree entries, untruncated). Retrieved and matched Git blob IDs for 243
tracked text source, configuration, test, documentation and patch files.
Reviewed the heartbeat, fault-ladder, board profile, build, host guard and
test paths, active and historical BOMs and descriptions; searched the
text corpus for GP26 / GP27 and related status terms. Historical patches,
old BOM revisions, generated KiCad/PCB, Gerbers, PDFs, images and video are
not regenerated or represented as freshly qualified. No change to board
geometry, components, firmware timing thresholds, transport or power wiring.

## Data flow (actual source)

| Stage | Source | Function |
|---|---|---|
| Fault observation | `src/fault_ladder.c`, `src/fault_ladder_decode.h` | GP27 ADC decode, debounce and latched faults; pending until a valid debounced reading |
| State transfer | `src/fanpico.c` | Core1 publishes the fault/tach/probe state to core0 |
| Shared decision | `src/k80_status.c/.h` | C07 sets healthy only on OK; pending ladder state is now a failing check |
| Host recipient | `src/fanpico.c` | C07 status line every 500 ms; WAIT/WARN/FAULT do not count as OK |
| Hardware recipient | `src/fanpico.c`, `src/heartbeat_0400z.c/.h` | GP26 uses that decision and the latest copied core0 ladder state; if either inhibits, no heartbeat pulses |
| Profile and build | `src/boards/0400Z_K80.h`, `CMakeLists.txt` | Same board definition supplies GP26; only this profile links the heartbeat module |

J5's decoded power-off indication is deliberately separate from fault bits.
It does not prove electrical isolation and cannot open a stuck relay. The
controller may be healthy before Cubix power is present; power-off status
must not become an eFuse fault. Core0 polls in software, not with a
free-running independent PWM output.

## Findings and corrections

- **Required (source consistency):** before this follow-up, C07 considered
  latched eFuse faults but not an unread ladder. With other inputs healthy,
  it could emit OK while GP26 was inhibited. Added the pending input to C07,
  preserving existing debounce/grace/severity behavior. The latest copied
  ladder snapshot still independently inhibits GP26 between evaluations.
- **Required (pin source):** the heartbeat header supplied a numeric default
  independent of the board header. The module now consumes the actual
  0400Z_K80 profile and the pin map test checks GP26 specifically. Other
  profiles retain their existing pin allocations, including the stock
  0804D tach multiplexer on GP26.
- **Required (documentation):** current README, unified plans, board docs
  and Rev 8 BOM must not say that heartbeat integration is absent. Historical
  C-series iteration notes retain original evidence with a current-status
  banner; patch archives and older BOMs remain historical. The top-level
  README leads with the new PCB and design comparison; upstream badges are
  identified as upstream, not Rev B qualification.
- **Open validation gate:** C07 still requires at least one bound probe and
  checks every bound probe; this is not proof that every card has two
  distinct correctly assigned probes. The eight-probe per-card requirement
  and temperature limits need a separate acceptance change and bench
  qualification. Do not substitute a green unit test for that evidence.
- **Open physical gate:** actual RP2350 target build, ESP32-C3 build,
  electrical isolation, physical cutoff and independent shutdown, manual
  rearm and stuck-relay behavior, temperature and airflow under load are
  unverified. Existing SAFE-01 and assembly holds remain.

## Verification

New regression on the pre-correction decision failed with the pending
ladder case while other inputs were healthy. The correction passed the
same test. The full available host suite, run from the exact retrieved
source with the proposed edits, exited 0 using Debian GCC 14.2.0:
1,152 fault-ladder corner checks, both Debounce/latch variants, 20-pin
map, four-bus simulation, eFuse budget, SSH policy simulation, Wi-Fi
module core, all three PWM simulations, C07 regression and GP26 sixteen
fault scenarios, five freshly copied fault-state cases, startup and clear
behavior. Source-glue checks verify pending and GP26 recipient references.

Netlink, TLS, MQTT, certificate renewal, module NAT and external llm.asm
guard checks skipped for missing local prerequisites. No target firmware
binary, physical watchdog timing, or thermal/electrical/mechanical
qualification was produced. Independent acceptance and owner signature
remain required; no claim of production readiness.
