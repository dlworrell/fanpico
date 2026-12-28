"""J-shaped intake duct for one NVIDIA Tesla K80, one 40 x 40 x 28 mm fan on top.

Coordinates: X = distance out from the card's end face (card is at X < 0),
Z = up (away from the motherboard), Y = across the card's thickness.
Card-end sizes are kept in the paper template's own terms:
  u = across the thickness, 0 at the lip edge on the circuit-board side
  v = down from the top of the lip
so Y = -u and Z = -v.

Three pieces: half A (plug side, tongue), half B (cover side, groove and snap arms) and a
two-blade guide vane held in slots between them. The swirl rings are optional extras.

Standalone usage (pure build123d, no `cad` wrapper required):
  python3 duct_standalone.py --out-dir out_duct
  python3 duct_standalone.py --part fit_check --out-dir out_duct
  python3 duct_standalone.py --part duct_half_a --part duct_half_b --part guide_vane --out-dir out_duct

Check: cad model dfm "$ID" --process printing --technology sls
"""
import argparse
import math
from pathlib import Path

import build123d as bd

try:
    from cad import model
except ImportError:
    def model(fn):
        return fn

# ---- card end, from the paper fit template (Thingiverse 7423592 / 6897454, CC BY-SA 4.0)
LIP_U, LIP_V, LIP_WALL = 21.5, 90.0, 2.0
PLUG_V0, PLUG_V1, PLUG_U = 15.3, 38.7, 5.0     # power-plug notch
EAR_U, EAR_HOLES = -7.7, (51.0, 69.0, 87.0)
HOLE_U = -3.7
LIP_FIT = 0.2                                   # shaved off the lip all round
LIP_DEEP = 4.0
# ---- fan, from Delta's FFB0412UHN-SP4Z sheet
FAN, FAN_PITCH, FAN_DEEP = 40.0, 32.0, 28.0
BORE = 37.5
# ---- duct
WALL = 2.0
U0, U1 = -3.0, 37.0                             # 40 mm wide; the Cubix cards sit about 50 mm apart
FAN_V = 5.0                                     # fan seat, about 10 mm below the card's top edge
D0 = 4.5                                        # fan stands clear of the card's end
THROAT_V = 14.0
VANE = 1.4
INSERT_D, INSERT_DEEP = 4.0, 8.0                # M3 x 5.7 heat-set insert
UC, DC = (U0 + U1) / 2, D0 + FAN / 2


def box(d0, d1, u0, u1, v0, v1):
    return bd.Pos((d0 + d1) / 2, -(u0 + u1) / 2, -(v0 + v1) / 2) * bd.Box(d1 - d0, u1 - u0, v1 - v0)


def prism_d(pts, d0, d1):
    """Polygon in (u, v), extruded along d."""
    f = bd.Face(bd.Wire.make_polygon([(d0, -u, -v) for u, v in pts], close=True))
    return bd.Solid.extrude(f, bd.Vector(d1 - d0, 0, 0))


def prism_u(pts, u0, u1):
    """Polygon in (d, v), extruded along u."""
    f = bd.Face(bd.Wire.make_polygon([(d, -u0, -v) for d, v in pts], close=True))
    return bd.Solid.extrude(f, bd.Vector(0, -(u1 - u0), 0))


def j(a, b, n=40):
    """Quarter ellipse, from straight down at the throat to straight in at the card."""
    return [(a * math.cos(t), THROAT_V + b * math.sin(t)) for t in (math.pi / 2 * i / n for i in range(n + 1))]


def jsolid(a, b, u0, u1, d_min=0.0):
    """Region between the card face and the J curve."""
    pts = [(d_min, THROAT_V)] + j(a, b)[:-1] + [(0.0, THROAT_V + b)]
    if d_min < 0:
        pts.append((d_min, THROAT_V + b))
    return prism_u(pts, u0, u1)


def lip_poly(o):
    """Lip outline moved inward by o."""
    r = o
    return [(r, r), (19.5 - 0.8 * r, r), (LIP_U - r, 12.0), (LIP_U - r, 78.0), (19.5 - 0.8 * r, LIP_V - r), (r, LIP_V - r),
            (r, PLUG_V1 + r), (PLUG_U + r, PLUG_V1 + r), (PLUG_U + r, PLUG_V0 - r), (r, PLUG_V0 - r)]


A_IN, B_IN = 43.0, 74.0
VANES = ((15.5, 17.0), (29.0, 46.0))
W_TOP, W_LOW, V_LOW = 28.0, 24.0, 40.0          # cover-side wall: wide under the fan, card width below


def cover(o_lo, o_hi, v0=THROAT_V, v1=120.0):
    """Band in (u, v) between two offsets from the cover-side wall's inside face."""
    at = lambda v: W_TOP + (W_LOW - W_TOP) * min(max((v - THROAT_V) / (V_LOW - THROAT_V), 0), 1)
    vs = [v0] + [v for v in (THROAT_V, V_LOW) if v0 < v < v1] + [v1]
    return [(at(v) + o_lo, v) for v in vs] + [(at(v) + o_hi, v) for v in reversed(vs)]


def fan_holes(d, v0, v1):
    s = FAN_PITCH / 2
    return [bd.Pos(DC + a * s, -(UC + b * s), -(v0 + v1) / 2) * bd.Cylinder(d / 2, v1 - v0) for a in (-1, 1) for b in (-1, 1)]


SPLIT = 15.0                                    # seam plane, across the thickness
BAND = 5.0                                      # seam rib, measured out from the inside curve
TONGUE = (1.65, 3.35, 3.0)                      # inner offset, outer offset, length
GROOVE = (1.5, 3.5, 3.4)
SLOT = 1.0                                      # vane slot depth in a 2 mm side wall
SNAPS = (42.0, 72.0)
SCREWS = (60.0, 84.0)


def shell(o0, o1, u0, u1, v_top, d_stop=0.0):
    """Strip following the J, between two offsets out from the inside curve."""
    s = jsolid(A_IN + o1, B_IN + o1, u0, u1) - jsolid(A_IN + o0, B_IN + o0, u0 - 1, u1 + 1)
    s += box(A_IN + o0, A_IN + o1, u0, u1, v_top, THROAT_V)
    return s & box(d_stop, 80, u0, u1, v_top, 130)


def on_curve(v, o):
    """Point (d, v) at offset o out from the inside curve, and the outward normal's angle."""
    t = math.asin((v - THROAT_V) / B_IN)
    d = A_IN * math.cos(t)
    n = (math.cos(t) / A_IN, math.sin(t) / B_IN)
    k = math.hypot(*n)
    n = (n[0] / k, n[1] / k)
    return d + o * n[0], v + o * n[1], math.degrees(math.atan2(n[1], n[0]))


def local(v, o0, o1, half, u0, u1):
    """Block in the curve's own frame: offsets o0..o1, 2 * half wide along the curve."""
    d, vv, ang = on_curve(v, (o0 + o1) / 2)
    return bd.Pos(d, -(u0 + u1) / 2, -vv) * bd.Rot(0, ang, 0) * bd.Box(o1 - o0, u1 - u0, 2 * half)


def rod(v, o, r, u0, u1):
    d, vv, _ = on_curve(v, o)
    return bd.Pos(d, -(u0 + u1) / 2, -vv) * bd.Rot(90, 0, 0) * bd.Cylinder(r, u1 - u0)


def wedge(g=0.0):
    """Eases the cover-side wall in to the narrower card opening."""
    def tri(x, v):
        w = bd.Wire.make_polygon([(1.9, -19.5 + x + g, -v), (1.9, -32.0, -v), (14.4 - x + 2 * g, -32.0, -v)], close=True)
        return bd.Face(w)
    low = bd.Solid.extrude(tri(0.0, 34.0), bd.Vector(0, 0, -90))
    top = bd.loft([tri(-7.0, THROAT_V), tri(0.0, 34.0)], ruled=True)
    return low + top


def rings(grow, u0, u1):
    out = None
    for a, b in VANES:
        r = jsolid(a + grow, b + grow, u0, u1) - jsolid(a - VANE - grow, b - VANE - grow, u0 - 1, u1 + 1)
        out = r if out is None else out + r
    return out


def cover_tab_off(shift, u0):
    """Where the vanes have no tab on the cover side: all of the inner vane, and the
    outer one past a cut square to its curve (the cover wall narrows there)."""
    n, t, p = (0.759, 0.651), (-0.651, 0.759), (17.2 - 0.651 * shift, 51.1 + 0.759 * shift)
    at = lambda a, b: (p[0] + a * n[0] + b * t[0], p[1] + a * n[1] + b * t[1])
    return prism_u([at(-9, 0), at(9, 0), at(9, 60), at(-9, 60)], u0, 30) + box(0, 20, u0, 30, 0, 36)


def vane_body():
    c = 0.2                                     # side clearance in the slots
    keep = box(2.2, 60, PLUG_U + 2 - SLOT + c, 30, THROAT_V, 120)
    keep += box(2.2, 60, 2 - SLOT + c, 30, PLUG_V1 + 2 + c, 120)
    keep = keep & prism_d(cover(-40.0, SLOT - c), 0, 60)
    keep -= wedge(0.3)
    keep -= cover_tab_off(0.0, 23.7)
    v = rings(0.0, 0.5, 30.0) & keep
    (a0, b0), (a1, b1) = VANES
    gap = jsolid(a1 - 0.4, b1 - 0.4, SPLIT - 0.7, SPLIT + 0.7) - jsolid(a0 - 0.4, b0 - 0.4, 0, 30)
    v += gap & box(2.2, 60, 0, 30, THROAT_V, 27.0)
    v += gap & box(2.2, 60, 0, 30, 36.0, 47.0)
    return v


def duct_body():
    """Both halves as one solid, before the seam is cut."""
    slope = [(U0, FAN_V), (U1, FAN_V), (U1, 15.5), (30.5, 21.0), (5.0, 21.0), (5.0, 16.8), (U0, 9.5)]
    out = prism_d(slope, 0.0, D0 + FAN)
    out += box(0.0, D0 - 0.5, 0.0, 21.0, 0.0, 8.0)            # closes the card's opening beside the fan
    for a in (D0 - 0.5, D0 + FAN - 8.5):        # insert bosses on the plug side
        out += prism_d([(U0, FAN_V), (6.0, FAN_V), (6.0, 14.8), (U0, 14.8)], a, a + 8.5)
    outer = prism_d([(5.0, THROAT_V), (W_TOP + WALL, THROAT_V), (W_LOW + WALL, V_LOW), (W_LOW + WALL, 130.0), (5.0, 130.0)], 0, 60)
    out += jsolid(A_IN + WALL, B_IN + WALL, 5.0, 32.0) & outer
    out += jsolid(A_IN + WALL, B_IN + WALL, 0.0, U1) & box(-1, 60, -1, 24.0 + WALL, PLUG_V1, 120)
    out += shell(0.5, BAND, 9.0, 21.0, FAN_V + 1)
    out += box(0, 3.5, EAR_U, 2.0, PLUG_V1, 92.5)            # screw ear
    out += box(0, 4.5, 0.0, 7.0, 2.0, PLUG_V0 - LIP_FIT)      # closes the corner above the plug
    for v in (60.0, 78.0):
        f = bd.Face(bd.Wire.make_polygon([(3.0, 7.0, -v + 1), (3.0, -1.0, -v + 1), (11.0, -1.0, -v + 1)], close=True))
        out += bd.Solid.extrude(f, bd.Vector(0, 0, -2.0))
    for v in SCREWS:
        out += rod(v, 8.4, 4.25, 8.5, 24.0) + local(v, 1.0, 8.4, 4.25, 8.5, 24.0)
    # inside
    bore = bd.Pos(DC, -UC, -(FAN_V + 1)) * bd.Cylinder(BORE / 2, 2.0)
    top = bd.Pos(DC, -UC, -(FAN_V + 2)) * bd.Circle(BORE / 2)
    bot = bd.Pos((2 + A_IN) / 2, -(PLUG_U + 2 + W_TOP) / 2, -THROAT_V) * bd.RectangleRounded(A_IN - 2, W_TOP - PLUG_U - 2, 4.0)
    cav = bore + bd.loft([top, bot], ruled=True)
    front = box(2.0, 60, -20, 40, 0, 120)
    inner = jsolid(A_IN, B_IN, 1.0, 32.0) & front
    cav += inner & prism_d([(PLUG_U + 2, THROAT_V)] + cover(0, 0)[:3] + [(PLUG_U + 2, 120.0)], 0, 60)
    cav += inner & box(-1, 60, 2.0, 24.0, PLUG_V1 + 2, 120)
    cav -= wedge()
    body = out - cav
    body = body + prism_d(lip_poly(LIP_FIT), -LIP_DEEP, 1.0) - prism_d(lip_poly(LIP_WALL), -LIP_DEEP - 1, 2.5)
    # vane slots
    s0 = PLUG_U + 2
    slot = box(2.0, 60, s0 - SLOT, s0 + 0.5, THROAT_V, PLUG_V1 + 2) + box(2.0, 60, 2 - SLOT, 2.5, PLUG_V1 + 2, 120)
    slot += prism_d(cover(-0.5, SLOT), 2, 60) - cover_tab_off(0.35, 23.0)
    body -= rings(0.15, 0.0, 31.0) & slot
    for h in fan_holes(INSERT_D, FAN_V - 1, FAN_V + INSERT_DEEP):
        body -= h
    for v in EAR_HOLES:                                      # slots: 3.5 wide, 2 mm of travel
        body -= box(-1, 5, HOLE_U - 1.75, HOLE_U + 1.75, v - 1, v + 1)
        for s in (-1, 1):
            body -= bd.Pos(2, -HOLE_U, -(v + s)) * bd.Rot(0, 90, 0) * bd.Cylinder(1.75, 6)
    return body


def half_a_body():
    """Plug side: ears, two fan inserts, the tongue, clearance holes for the seam screws."""
    h = duct_body() & box(-20, 90, -30, SPLIT, -40, 140)
    h += shell(TONGUE[0], TONGUE[1], SPLIT - 1, SPLIT + TONGUE[2], FAN_V + 3, 6.0)
    for v in SCREWS:
        h -= rod(v, 8.4, 1.7, 0, 30)
    return h


def half_b_body():
    """Cover side: two fan inserts, the groove, the snap arms, inserts for the seam screws."""
    h = duct_body() & box(-20, 90, SPLIT, 60, -40, 140)
    h -= shell(GROOVE[0], GROOVE[1], SPLIT - 1, SPLIT + GROOVE[2], FAN_V + 2.5, 5.5)
    for v in SCREWS:
        h -= rod(v, 8.4, INSERT_D / 2, SPLIT - 1, SPLIT + INSERT_DEEP)
    for v in SNAPS:
        arm = local(v, BAND + 0.8, BAND + 2.4, 3.5, 6.0, 26.0)
        root = local(v, 1.0, BAND + 2.4, 3.5, 22.5, 26.0)
        d, vv, ang = on_curve(v, 0.0)
        hook = bd.Face(bd.Wire.make_polygon([(BAND + 1.0, -8.8, 0), (BAND - 0.8, -8.8, 0), (BAND - 0.8, -7.7, 0), (BAND + 1.0, -6.0, 0)], close=True))
        hook = bd.Pos(d, 0, -vv) * bd.Rot(0, ang, 0) * bd.Pos(0, 0, -3.5) * bd.Solid.extrude(hook, bd.Vector(0, 0, 7))
        h += arm + root + hook
    return h


def one(s):
    ss = s.solids()
    assert len(ss) == 1, f"{len(ss)} solids: {[round(x.volume, 1) for x in ss]}"
    return ss[0]


@model
def duct_half_a():
    b = one(half_a_body()); b.label = "half_a"; b.color = "#3f9b4f"
    return b


@model
def duct_half_b():
    b = one(half_b_body()); b.label = "half_b"; b.color = "#8DC73F"
    return b


@model
def guide_vane():
    b = one(vane_body()); b.label = "guide_vane"; b.color = "#f28500"
    return b


@model
def fit_check():
    b = one(duct_body() & box(-10, 3.9, -20, 26.5, -3.0, 120) - prism_d(lip_poly(LIP_WALL), -5, 6))
    b.label = "fit_check"
    b.color = "#f28500"
    return b


def swirl_body(hand):
    h = 10.0
    ring = bd.extrude(bd.RectangleRounded(FAN, FAN, 3.0), h) - bd.Cylinder(BORE / 2, 50)
    hub = bd.Cylinder(7.5, h, align=(bd.Align.CENTER, bd.Align.CENTER, bd.Align.MIN))
    s = ring + hub
    for i in range(7):
        prof = bd.Rot(0, 0, i * 360 / 7) * bd.Pos(13.2, 0) * bd.Rectangle(12.4, 1.4)
        s += bd.Solid.extrude_linear_with_rotation(prof.face(), (0, 0, 0), (0, 0, h), hand * 28.0)
    for a in (-16, 16):
        for b in (-16, 16):
            s -= bd.Pos(a, b, 0) * bd.Cylinder(1.8, 50)
    return s


@model
def swirl_ring_a():
    b = one(swirl_body(1)); b.label = "swirl_a"; b.color = "#0047ab"
    return b


@model
def swirl_ring_b():
    b = one(swirl_body(-1)); b.label = "swirl_b"; b.color = "#0047ab"
    return b


PARTS = {
    "duct_half_a": duct_half_a,
    "duct_half_b": duct_half_b,
    "guide_vane": guide_vane,
    "fit_check": fit_check,
    "swirl_ring_a": swirl_ring_a,
    "swirl_ring_b": swirl_ring_b,
}


def main():
    parser = argparse.ArgumentParser(
        description="Standalone STEP/STL exporter for the NVIDIA Tesla K80 J-shaped intake duct."
    )
    parser.add_argument(
        "--part",
        action="append",
        choices=list(PARTS.keys()) + ["all"],
        help="Part(s) to export (repeat flag for multiple). Defaults to 'all'.",
    )
    parser.add_argument(
        "--out-dir",
        default="out_duct",
        help="Output directory for STEP/STL files (default: out_duct).",
    )
    args = parser.parse_args()

    selected = list(PARTS.keys()) if (not args.part or "all" in args.part) else args.part
    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)

    for name in selected:
        solid = PARTS[name]()
        stem = solid.label or name
        bd.export_step(solid, str(out / f"{stem}.step"))
        bd.export_stl(solid, str(out / f"{stem}.stl"))
        print(f"Exported {stem}.step and {stem}.stl")

    print(f"Done. Files written to {out.resolve()}")


if __name__ == "__main__":
    main()
