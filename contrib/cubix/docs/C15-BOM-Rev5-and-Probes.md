# CUBIX: C15 Rev 5 BOM and the temperature probes

> **Current Rev B status (2026-12-28):** This is a historical iteration record.
> GP26 is now integrated into the 0400Z_K80 firmware and uses the C07
> health decision and latest GP27 fault state. Earlier pin reservations,
> outstanding software items and BOM decisions below describe that iteration.
> See [current Rev B review](REV-B-GP26-RECONCILIATION.md); hardware and SAFE-01
> qualification are still open.

**Prepared by Claude · December 11, 2026 · Design iteration, not a wiring release**

C15 updates the parts list for the C14 board (the 4-fan RP2350-Zero carrier, firmware profile `0400Z_K80`) and settles the temperature probes.

- Parts list: `CLAUDE-CUBIX-K80-BOM-Rev5-2026-12-11-DRAFT.csv` (37 rows).
- Both files are also on the fanpico development branch `claude/cubix-k80-development`, under `contrib/cubix/`.

No existing file was changed. Em's hold still stands, and SAFE-01 (the independent cutoff) is still required and unpriced.

---

## The probes

**Part:** **DS18B20+**, the genuine Analog Devices part, TO-92 package. Buy 10: 8 fitted and 2 spares.

- **Buy only from an authorized source:** Adafruit (#374, $3.95), Digi-Key, Mouser or Newark ($6.75 each; $5.83 at 10+). Forum reports say most DS18B20s sold on Amazon, eBay and AliExpress are counterfeits. They often misbehave, especially in parasite-power mode.
- **Run them in powered mode,** with three wires: ground, data and 3.3 V. Em's review assumes externally powered probes, and powered mode avoids the parasite-power behaviour where fakes fail most.
- **Why the bare TO-92 rather than a waterproof cabled probe:** the plastic body insulates, so a probe touching the heatsink can't bond the board's ground to the card (Em's C05). The flat face sits directly on the heatsink. Waterproof probes have a stainless can, a shield wire to manage, and a 6 mm tube that may not fit between the fins.

**Placement:** two per K80, one on the heatsink over each of the card's two GPUs.
- Put the flat face against the heatsink, bonded with **non-conductive** thermal adhesive (MOUNT-01).
- Never put a probe on a GPU die. Em's C05 also warns that a detached probe reads a plausible cool value, so check the bonds at every inspection.
- Final positions get set during the pilot duct test (PRINT-01), favouring the exhaust end of each heatsink. That's where the air is hottest.
- The K80s also report their own die temperatures. The probes are the independent check, not a replacement.

**Wiring: one bus per card.** This is the fix for Em's C01, where one shorted probe wire silences all eight probes.

| Card | Bus pin | Probes |
|---|---|---|
| K80-1 | GP12 | GPU A, GPU B |
| K80-2 | GP13 | GPU A, GPU B |
| K80-3 | GP14 | GPU A, GPU B |
| K80-4 | GP15 | GPU A, GPU B |

- **Harness:** one 3-wire harness per card, with both probes daisy-chained along it (not a star). Keep it under 1 m, ending in a keyed 3-pin plug.
- **At the board, per bus:** a 4.7 kΩ data pull-up to 3.3 V, a series resistor and a TVS diode (PROT-04), and 3.3 V through that card's current-limited switch (PROT-03).
- **Labels:** label every probe with its card, its GPU and its 64-bit ROM ID. Record the table, and bind each ROM ID to its position in the firmware config (Em's C03).
- **Interim solder jumpers:** today's firmware reads only GP12. Put three solder jumpers on the carrier that join buses 2–4 to GP12, closed by default. All eight probes then work now as one bus. Open the jumpers when the per-card firmware arrives. The cards are wired separately from day one, and no respin is needed.

**Firmware for per-card buses** (Fanpico reads one bus today) is the next firmware item. Until then, the C03 profile's rule stands: a missing or stale probe reports its default temperature and is never treated as cold.

## Rev 5 BOM changes (from Rev 4)

| Item | Change |
|---|---|
| MCU-01 | **RP2350-Zero selected**, 2 bought (1 + spare): $6.96–16.99 |
| MCU-01-ALT | Removed. The carrier is drawn for the Zero (the same GPIO numbers would run on a Pico 2 with a different carrier) |
| PCB-01 | 0400Z carrier pilot lot: $10–35 (was $15–40) |
| PCB-02 | One SN74AHCT126; no 74HC4051 or CD74HC4050; no motherboard-fan headers: $10–30 (was $30–60) |
| PCB-03 | Assembly: $30–70 (was $40–80) |
| TMP-01 | 10 genuine DS18B20+: $39.50–67.50 (was $31.60–50.00 for 8, SKU not chosen) |
| HARN-01 | Four per-card probe harnesses with ROM-ID labels |
| MOUNT-01 | **New:** non-conductive thermal adhesive, $8–20 |
| PROT-04 | Adds the 4.7 kΩ pull-ups for GP12–GP15 and the GP26 supply divider |
| DSP-01 | LCD on GP6–GP9 (SPI0) |

**Totals:**
- **Cooling and controller:** $592.61–1,265.74. Rev 4 was $615.75–1,279.25: the smaller board saves more than the genuine probes and adhesive add.
- **Host purchases:** unchanged at $213–564.
- **SAFE-01:** still unpriced.

All prices are allowances, not quotes.

## Still open

- Per-card 1-Wire firmware (reading GP12–GP15 separately).
- Choosing the thermal adhesive product and the probe harness connector.
- Final probe positions, from the pilot duct test.
- C06 (0% fan duty at boot), C07 (the `OK`/`FAULT` line), the GP26 monitor and the GP28 heartbeat.
- Drawing the 0400Z carrier schematic.
