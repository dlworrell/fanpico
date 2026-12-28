#!/usr/bin/env python3
"""efuse_budget.py - eFuse fault budget for the CUBIX K80 0400Z carrier (C17).

SPDX-License-Identifier: GPL-3.0-or-later

A worst-case calculation from datasheet values, not a circuit simulation.
It checks that one shorted fan branch trips only its own eFuse, that the
input eFuse acts before the 12 V supply's own overload protection, and it
shows the cases that still need bench data.

Sources (December 2026):
  TPS2595xx datasheet rev C (TI SLVSDN5C): RILM = 2000/(ILIM - 0.04),
      limit +/-7.5%, TSD 157 C, RthJA 65.6 C/W (JEDEC), default slew
      38.2 V/ms at 12 V, FLT asserted on thermal shutdown only (Table 2).
  TPS25982 datasheet rev D (TI SLVSEI3D): RILIM = 1460/(ILIM - 0.11),
      182 ohm -> 7.23-9.07 A and 300 ohm -> 4.36-5.66 A over temperature,
      fast trip 210% of ILIM, default slew 7.35 V/ms at 12 V, PG pin.
  Mean Well LRS-150-12: 12.5 A, overload 110-140%, O/P-FG 1.25 kVAC.
  Delta FFB0412UHN-SP4Z: 1.01 A maximum running current.

Exit status 0 when every check passes; INFO and OPEN lines do not fail.
"""

import sys

V_IN = 12.0

# --- fan branch eFuse: TPS259540 (latch-off, 13.7 V clamp) ---------------
R_ILM = 1370.0                       # E96, ohms
BR_TYP = 2000.0 / R_ILM + 0.04       # A
BR_TOL = 0.075
BR_MIN, BR_MAX = BR_TYP * (1 - BR_TOL), BR_TYP * (1 + BR_TOL)
TSD_C = 157.0
RTH_JA = 65.6                        # C/W, JEDEC board; a real layout differs
BR_SLEW = 38.2                       # V/ms, dVdt pin open, 12 V

# --- input eFuse: TPS259824O (circuit breaker, 16.9 V OVLO) -------------
R_ILIM = 210.0                       # E96, ohms
IN_TYP = 1460.0 / R_ILIM + 0.11
IN_MIN, IN_MAX = IN_TYP * (1 - 0.125), IN_TYP * (1 + 0.14)   # widest datasheet spread
IN_SLEW = 7.35                       # V/ms, dVdt pin open, 12 V

# --- supply: LRS-150-12 --------------------------------------------------
PSU_RATED = 12.5
PSU_OLP_MIN = PSU_RATED * 1.10

# --- loads ---------------------------------------------------------------
FAN_MAX = 1.01                       # A per fan, Delta maximum (not the start-up peak)
FANS = 4
LOGIC = 0.30                         # A at 12 V: RP2350-Zero, LCD, probes, future Wi-Fi module
FAN_CAP_UF = 10.0                    # per branch (>= 4.7 uF per Delta)
BOARD_CAP_UF = FANS * FAN_CAP_UF + 22.0 + 10.0   # + buck input + misc

failures = 0


def line(tag, text):
    print(f"{tag:5} {text}")


def check(ok, text):
    global failures
    line("ok" if ok else "FAIL", text)
    if not ok:
        failures += 1


print(f"branch limit  R_ILM {R_ILM:.0f} ohm: {BR_TYP:.2f} A typ, {BR_MIN:.2f}-{BR_MAX:.2f} A")
print(f"input limit   R_ILIM {R_ILIM:.0f} ohm: {IN_TYP:.2f} A typ, {IN_MIN:.2f}-{IN_MAX:.2f} A, fast trip {2.1 * IN_TYP:.1f} A")
print(f"supply        {PSU_RATED} A rated, overload from {PSU_OLP_MIN:.2f} A")
print()

normal = FANS * FAN_MAX + LOGIC
check(normal < IN_MIN - 1.0,
      f"normal running: {normal:.2f} A drawn, input trips no lower than {IN_MIN:.2f} A")

one_short = BR_MAX + (FANS - 1) * FAN_MAX + LOGIC
check(one_short < IN_MIN - 1.0,
      f"one fan branch shorted: {one_short:.2f} A total; only that branch trips "
      f"(margin {IN_MIN - one_short:.2f} A)")

two_short = 2 * BR_MAX + (FANS - 2) * FAN_MAX + LOGIC
check(two_short < IN_MIN,
      f"two branches shorted at once: {two_short:.2f} A, still below the input trip")

check(IN_MAX < PSU_OLP_MIN,
      f"input eFuse ({IN_MAX:.2f} A max) acts before the supply's overload "
      f"({PSU_OLP_MIN:.2f} A min), so the 12 V rail does not sag first")

for c, slew, name in ((FAN_CAP_UF, BR_SLEW, "branch"), (BOARD_CAP_UF, IN_SLEW, "input")):
    inrush = c * slew / 1000.0       # uF * V/ms = mA -> A
    limit = BR_MIN if name == "branch" else IN_MIN
    check(inrush < 0.5 * limit,
          f"{name} capacitor inrush: {c:.0f} uF x {slew} V/ms = {inrush:.2f} A "
          f"(limit {limit:.2f} A)")

p_short = V_IN * BR_MAX
check((TSD_C - 50.0) / RTH_JA < p_short,
      f"hard short in a branch: {p_short:.1f} W in the eFuse, far above what it can shed "
      f"-> thermal shutdown, latch-off, FLT low")

all_short = FANS * BR_MAX + LOGIC
line("INFO", f"all four branches shorted: {all_short:.2f} A may also trip the input; "
     f"every fan is lost either way")

for ta in (25.0, 50.0):
    p_ok = (TSD_C - ta) / RTH_JA
    v_drop = p_ok / BR_TYP
    line("INFO", f"soft overload at {ta:.0f} C board: a branch can sit in current limit "
         f"with no FLT while its drop is under {v_drop:.2f} V (fan still near "
         f"{V_IN - v_drop:.1f} V); only tach and temperature show it")

cold = FANS * BR_MAX + LOGIC
line("OPEN", f"cold start, worst case every fan at its branch limit: {cold:.2f} A vs input "
     f"min {IN_MIN:.2f} A; measure the fan start-up peak (C11 check 1), then size "
     f"the input ITIMER blanking capacitor to ride through it")

print()
print("checks:", "all passed" if not failures else f"FAILED ({failures})")
sys.exit(1 if failures else 0)
