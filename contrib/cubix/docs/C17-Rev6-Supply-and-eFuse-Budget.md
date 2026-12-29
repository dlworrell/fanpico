# CUBIX: C17 Rev 6, the 12 V supply and the eFuse budget

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

**Prepared by Claude · December 11, 2026 · Design correction, not a wiring release**

C17 makes three corrections the owner approved on December 11:

1. **No USB isolator.** Instead, the external 12 V supply's output must float from earth.
2. **The input eFuse limit rises from about 5 A to about 7 A,** fed by a supply of 10 A or more.
3. **An eFuse fault budget,** so the protection settings rest on numbers rather than allowances.

- Parts list: `CLAUDE-CUBIX-K80-BOM-Rev6-2026-12-11-DRAFT.csv` (37 rows).
- On the fanpico development branch `claude/cubix-k80-development`: `contrib/cubix/efuse_budget.py`, this note under `contrib/cubix/docs/`, and the Rev 6 BOM under `contrib/cubix/bom/`.
- No existing Dropbox file was changed.

Em's hold still stands, and SAFE-01 (the independent cutoff) is still required.

---

## Correction to earlier work: the eFuses were never simulated

C12 named the eFuses, and C13's tests start from the point where a fault pin is already low. Neither modelled the eFuses themselves. Before C17, the eFuse settings rested only on the datasheets' front pages. This iteration adds a worst-case calculation from the full datasheets.

**It is still a calculation, not a circuit simulation.** The bench tests in C11–C13 remain the real proof.

## 1. The 12 V supply replaces the USB isolator

The 12 V comes from an **external supply** (PWR-03). It feeds everything on the board through the input eFuse: the fans, the 5 V regulator for the RP2350-Zero, the LCD, the probes, and the planned Wi-Fi module.

**Why no isolator is needed:** the board could act as a bridge only if its ground connected to two systems at once. Remove the second connection and there is no loop:

- **USB to the Mac:** stays. It becomes the board's one ground reference.
- **The 12 V supply's DC−:** must **not** connect to mains earth (PWR-03).
- **The K80 heatsinks and chassis:** no connection, because the probes are mounted insulated (C15).

With the Wi-Fi module (planned), USB is only needed for flashing and can stay unplugged in normal use. That removes the Mac connection too.

**Supply requirements:**

| Requirement | Why |
|---|---|
| 12 V, **10 A or more** | Its overload protection must sit above the input eFuse's highest trip point (8.05 A), so the eFuse acts first and the 12 V rail doesn't sag for every fan (Em's B02) |
| **DC output floating from earth** | No second ground path |
| Its own short and overload protection | Backstop behind the eFuses |
| Output set to 12.0 V | The fan branch clamps at 13.0–14.1 V; the fan's operating maximum is 13.8 V |

**What qualifies, and what doesn't** (checked against Mean Well datasheets):

- **Mean Well LRS-150-12: qualifies.** 12.5 A; output isolated from the earth terminal (O/P-FG withstand 1.25 kVAC, 100 MΩ). Overload protection at 110–140% in hiccup mode; overvoltage shutdown at 13.8–16.2 V.
  - It's a screw-terminal module. It needs a closed enclosure, a fused and earthed IEC inlet, and mains wiring by a qualified person (Em's A01–A04). Its earth terminal goes to mains earth; its DC output stays floating.
- **A two-prong (Class II, double-insulated) brick of 10 A or more: qualifies.** It has no earth pin, so its output can't be earthed.
- **Mean Well GST160A12-R7B: does not qualify** as sold. It's a three-prong brick, and its datasheet says "O/P-FG: SHORT" and "-V connected to AC FG": the output negative is earthed. Many three-prong bricks are built this way. Mean Well offers a C6P plug option with "FG not connected to output connector", but only as a custom order.

**Check any supply before use:** unplugged, measure between DC− and the mains plug's earth pin. There must be no continuity.

**Shared power strips (Em's D04):** if the fan supply and the Cubix share a strip or UPS, power can return to both at once. The kit guard and SAFE-01 must keep the GPUs idle until cooling is proven again.

## 2. The eFuse settings

| | Fan branch (×4) | 12 V input |
|---|---|---|
| Part | TI TPS259540 | TI **TPS259824O** (circuit breaker, 16.9 V overvoltage cut-off) |
| Limit resistor | **1370 Ω** (R = 2000 / (I − 0.04)) | **210 Ω** (R = 1460 / (I − 0.11)) |
| Limit | 1.50 A typ, **1.39–1.61 A** | 7.06 A typ, **6.18–8.05 A** over temperature; fast trip 14.8 A |
| After a fault | Latches off on thermal shutdown | Latches off (RETRY_DLY tied to ground) |
| Flag to the C13 ladder | FLT, **only at thermal shutdown** | **PG** (open-drain, low whenever the output isn't up). The part has no FLT pin |
| Overvoltage | Output clamp 13.0–14.1 V | Shutdown at 16.3–17.3 V |
| Turn-on slew (dVdt pin open) | 38.2 V/ms | 7.35 V/ms |

**Two things the datasheets made clear:**

- **The branch fault pin doesn't go low while the eFuse is limiting current** (TPS2595x datasheet, Table 2). A hard short is caught: about 19 W in a 2 × 2 mm chip trips thermal shutdown fast, and the chip latches off and flags. But a fan drawing just over 1.5 A at nearly full voltage can sit current-limited indefinitely with no flag. Only the tach and the temperatures reveal it.
- **The input part reports through Power Good, not a fault pin.** Wired into the ladder in place of a fault output, it reads "input not OK" the same way, including when there's no 12 V at all. This settles the C13 "verify" note.

## 3. The fault budget (`contrib/cubix/efuse_budget.py`)

Worst-case values throughout: branch limits at +7.5%, fans at Delta's 0.75 A maximum, and 0.3 A for the logic and the Wi-Fi module.

| Case | Result |
|---|---|
| Normal running | 3.30 A, against an input trip of at least 6.18 A: **pass** |
| **One fan branch shorted** | 4.16 A: only that branch trips, 2.02 A of margin: **pass** |
| Two branches shorted at once | 5.02 A, still below the input trip: **pass** |
| Input eFuse vs. the supply | eFuse trips by 8.05 A; LRS-150-12 overload starts at 13.75 A: **pass** |
| Branch capacitor inrush | 10 µF × 38.2 V/ms = 0.38 A: **pass** |
| Input capacitor inrush | ~72 µF × 7.35 V/ms = 0.53 A: **pass** |
| Hard short in a branch | 19.3 W: thermal shutdown, latch-off, FLT low: **pass** |
| All four branches shorted | 6.75 A may also trip the input. Every fan is lost either way: info |
| Soft overload | No flag while the branch drop is under about 1.1–1.3 V: info |
| **Cold start, every fan peaking at its branch limit** | 6.75 A against an input minimum of 6.18 A: **open** |

**The old 5 A input setting fails this budget.** With a 300 Ω resistor, one shorted fan leaves only 0.19 A of margin before the input eFuse trips too, and two shorted fans would trip it outright. That's the problem C17 fixes.

**The one open item: cold start.** If all four fans briefly draw their full branch limit at power-up, the input could trip. Delta says its 0.75 A maximum is not the start-up peak. So:
1. Measure one fan's start-up current on the bench (C11 check 1).
2. Size the input eFuse's ITIMER capacitor so it rides through that peak. ITIMER lets the current exceed the limit briefly, while staying below the 14.8 A fast trip.

To rerun: `python3 contrib/cubix/efuse_budget.py`. It exits non-zero if any check fails. Change a value at the top and rerun.

## Rev 6 BOM changes (from Rev 5)

| Item | Change |
|---|---|
| PWR-03 | External 12 V, **10 A or more, floating output**: $30–80. LRS-150-12 named as a verified example; GST160A12-R7B ruled out |
| ISO-01 | **Removed** (was $10–20) |
| PROT-01 | Variant fixed: **TPS259824O**, 210 Ω, latch-off; PG to the fault ladder |
| PROT-02 | **1370 Ω**, 1.39–1.61 A; FLT only at thermal shutdown |
| PWR-02 | 10 µF per branch in the budget; rated 25 V or more |
| PWR-05 | Also feeds the planned Wi-Fi module |

**Totals:**
- **Cooling and controller: $612.61–1,265.74.** Rev 5 was $592.61–1,265.74. The supply now has a $30 floor instead of $0 for reusing one on hand; $0 still applies if a supply you own passes the floating check.
- **Host purchases:** $213–564.
- **SAFE-01:** still unpriced.

## Changes to earlier documents

- **C12, Layer 3:** "Isolate the USB data" is replaced by the floating-supply rule above. Its other points still stand: one deliberate ground reference, insulated probes.
- **C13:** the input flag comes from the TPS259824O's PG pin. The ladder circuit and firmware are unchanged.

## Still open

- Measure the fan start-up current, then choose the ITIMER capacitor.
- Choose the reverse-polarity part.
- Choose the actual supply, and check it floats.
- The Wi-Fi module and the encrypted management link (paused; nothing committed yet).
- C06, C07, the GP26 monitor, the GP28 heartbeat, and the carrier schematic.
