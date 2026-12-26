"""Place the 0400Z_K80 board, export it for routing, and finish it.
SPDX-License-Identifier: GPL-3.0-or-later

  python3 gen_pcb.py place     board.kicad_pcb + /tmp/k80/board.dsn
  (route the .dsn with Freerouting, giving /tmp/k80/board.ses)
  python3 gen_pcb.py again     export the routed board for another pass
  python3 gen_pcb.py finish    import the routes, add stitching, fill, save

Coordinates are millimetres from the board's top-left corner, seen from above.
Large parts are placed exactly; small parts go to the free spot nearest to
the place asked for.
"""
import math
import os
import subprocess
import sys

import pcbnew

import design
import gen_sch
from gen_lib import KI, LIB, U
from gen_sch import NAME, parse

W = H = 100.0
OX, OY = 50.0, 50.0
PCB = os.path.join(KI, NAME + ".kicad_pcb")
TMP = "/tmp/k80"
mm = pcbnew.FromMM
V = lambda x, y: pcbnew.VECTOR2I(mm(x + OX), mm(y + OY))
FP_DIR = os.environ.get("KICAD9_FOOTPRINT_DIR", "/usr/share/kicad/footprints")
FANX = [35.0, 51.3, 67.6, 83.9]

# exact positions: ref -> (x, y, rotation)
FIX = {
    "H1": (4, 4, 0), "H2": (96, 4, 0), "H3": (4, 96, 0), "H4": (96, 96, 0),
    "J1": (6, 16, 270), "Q1": (16.2, 6.6, 180), "U1": (20, 24, 270),
    "U2": (10.6, 47.6, 180), "U3": (5.5, 66.8, 0), "U5": (11.6, 80.2, 90), "U4": (88, 52, 270),
    "U6": (60, 47, 0), "J3": (73.5, 69.5, 90), "J4": (81, 94, 0),
    "J21": (29, 94, 0), "J22": (42, 94, 0), "J23": (55, 94, 0), "J24": (68, 94, 0),
    "J5": (10.9, 94, 0), "U35": (21, 94.5, 0), "R67": (18, 91.9, 0), "R68": (18, 97.2, 180),
    "SW1": (8, 30.5, 0), "SW2": (32, 73, 0), "U32": (34, 52, 0),
}
# wished positions, in order of importance
WISH = [
    ("D1", 22.4, 13.8, 0), ("R1", 26.4, 14, 90), ("D2", 15.6, 15.3, 0),
    ("C3", 15.6, 22, 180), ("R4", 15.6, 23.6, 180), ("R5", 15.6, 25.2, 180), ("C1", 14.5, 18.5, 90), ("C2", 17, 20, 90),
    ("R2", 12.8, 23.5, 90), ("R3", 15.6, 26.9, 0), ("C4", 19, 28.2, 270),
    ("C6", 25.2, 24, 90), ("C5", 27, 27, 90), ("D3", 25, 31, 0), ("F1", 17, 33, 90), ("C7", 14, 34.8, 0),
    ("C8", 3.5, 34.8, 0), ("C9", 4, 32.8, 0), ("D4", 22.5, 40, 90), ("R6", 22.5, 44, 90),
    ("D6", 18, 62, 90), ("C12", 3.5, 90.9, 0), ("D5", 95, 39.8, 0), ("C13", 88, 40, 0), ("C10", 83, 40.5, 0), ("C11", 79, 41, 0),
    ("C14", 65, 44.5, 90),
]
for i, n in enumerate(("R7", "R8", "R9", "R10", "R11", "R12", "R13", "R14")):
    WISH.append((n, 54.2 if i < 4 else 66, 44 + 1.75 * (i % 4) + (0 if i < 4 else 2), 0))
_c, _r, _d = 15, 15, 7
for i, x in enumerate(FANX):
    j = i + 1
    FIX[f"J1{j}"] = (x - 3.8, 4.2, 0)
    FIX[f"U1{j}"] = (x - 2.2, 21, 90)
    FIX[f"C{_c + 2}"] = (x - 4.2, 13.6, 90)
    FIX[f"D{_d}"] = (x + 1.5, 12.4, 90)
    FIX[f"SW1{j}"] = (x + 1, 34, 0)
    WISH += [(f"C{_c}", x + .2, 23.4, 0), (f"R{_r + 2}", x - 5.4, 19.7, 180), (f"C{_c + 1}", x - 5.4, 21.6, 180),
             (f"R{_r}", x - 5, 23.5, 0), (f"R{_r + 1}", x - 5, 25.2, 180), (f"C{_c + 3}", x + 1.5, 17.6, 0),
             (f"R{_r + 5}", x + 6, 9, 0), (f"D{_d + 2}", x + 6, 11.8, 0), (f"D{_d + 1}", x + 6, 15.5, 0),
             (f"R{_r + 3}", x + 6, 18.3, 180), (f"R{_r + 4}", x + 6, 20.1, 0)]
    _c, _r, _d = _c + 4, _r + 6, _d + 3
for i, x in enumerate((31.5, 44.5, 57.5, 70.5)):
    j = i + 1
    WISH += [(f"U2{j}", x, 86, 0), (f"C{31 + 2 * i}", x - 3.2, 83, 0), (f"C{32 + 2 * i}", x + 3.4, 88.4, 90),
             (f"R{41 + 2 * i}", x - 3.2, 88.8, 90), (f"R{42 + 2 * i}", x + 2, 82.6, 0)]
WISH += [
    ("U25", 51, 77.5, 0), ("R39", 38, 75, 0), ("R40", 38, 77, 0),
    ("U26", 71, 74.5, 0), ("R49", 71, 78, 0), ("R50", 67, 74, 90), ("C39", 67, 77.5, 0), ("C40", 76, 74.5, 90),
    ("R51", 88, 66, 90), ("R52", 86, 66, 90), ("R53", 80, 74, 0), ("C41", 84, 74, 0),
    ("R54", 72, 46, 0), ("R55", 72, 48, 0), ("R56", 72, 50, 0), ("R57", 72, 52, 0), ("C42", 72, 54, 0),
    ("U31", 45, 45, 0), ("C43", 45, 41.8, 0), ("R58", 49, 45, 90), ("R59", 40.5, 45, 90), ("D19", 45, 49, 0), ("D20", 45, 53, 0),
    ("C44", 34, 45.8, 0), ("U33", 28, 60, 0), ("C45", 28, 57, 0), ("R60", 34, 61, 0), ("R61", 34, 59, 0), ("C46", 34, 63, 0),
    ("R66", 40.5, 52, 90), ("D23", 40.5, 57, 90),
    ("U34", 82, 85, 0), ("C47", 78, 85, 90), ("C48", 86, 84, 90), ("R62", 78, 81, 0), ("Q2", 90, 87, 0), ("R63", 86, 80.5, 0),
    ("R64", 90, 83.5, 0), ("D21", 85, 89, 0), ("R65", 94, 83, 90), ("D22", 94, 88, 90),
    ("TP1", 24, 17.5, 0), ("TP2", 28, 35, 0), ("TP3", 24, 48, 0), ("TP4", 60, 56, 0), ("TP5", 24, 52, 0), ("TP6", 50, 57, 0),
    ("TP7", 54, 57, 0), ("TP8", 46, 57, 0), ("TP9", 68, 57, 0), ("TP10", 50, 61, 0), ("TP11", 42, 61, 0), ("TP12", 46, 61, 0),
    ("TP13", 64, 70, 0), ("TP14", 11.5, 26.5, 0),
    ("R71", 57, 72, 0), ("Q3", 60.5, 73, 0), ("C49", 24.3, 90.5, 0), ("R69", 24.3, 88.5, 0), ("D24", 25, 84, 90), ("R70", 25, 80, 90), ("TP15", 27, 76, 0),
]


def netlist():
    os.makedirs(TMP, exist_ok=True)
    subprocess.run(["kicad-cli", "sch", "export", "netlist", "-o", f"{TMP}/n.net", f"{KI}/{NAME}.kicad_sch"],
                   check=True, stdout=subprocess.DEVNULL)
    nets = next(e for e in parse(open(f"{TMP}/n.net").read())[0] if e[0] == "nets")
    return {(k[1][1].strip('"'), k[2][1].strip('"')): n[2][1].strip('"') for n in nets[1:] for k in n[3:] if k[0] == "node"}


def zone(b, net, layers, pts, prio, name, solid=False, clr=.25):
    z = pcbnew.ZONE(b)
    ls = pcbnew.LSET()
    for l in layers:
        ls.AddLayer(l)
    z.SetLayerSet(ls)
    z.SetNet(b.FindNet(net))
    z.SetAssignedPriority(prio)
    z.SetZoneName(name)
    z.SetLocalClearance(mm(clr))
    z.SetMinThickness(mm(.25))
    z.SetThermalReliefGap(mm(.25))
    z.SetThermalReliefSpokeWidth(mm(.5))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL if solid else pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    o = z.Outline()
    o.NewOutline()
    for x, y in pts:
        o.Append(V(x, y))
    b.Add(z)
    return z


def rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def via(b, x, y, net, d=.6, drill=.3):
    v = pcbnew.PCB_VIA(b)
    v.SetPosition(V(x, y)); v.SetWidth(mm(d)); v.SetDrill(mm(drill)); v.SetNet(b.FindNet(net))
    v.SetLocked(True)
    b.Add(v)


def text(b, t, x, y, sz=1.0, layer=pcbnew.F_SilkS, ang=0):
    k = pcbnew.PCB_TEXT(b)
    k.SetText(t); k.SetPosition(V(x, y)); k.SetLayer(layer)
    k.SetTextSize(pcbnew.VECTOR2I(mm(sz), mm(sz))); k.SetTextThickness(mm(sz * .15))
    k.SetTextAngleDegrees(ang)
    if layer == pcbnew.B_SilkS:
        k.SetMirrored(True)
    b.Add(k)


def court(f):
    c = f.GetCourtyard(pcbnew.F_CrtYd)
    x = c.BBox()
    q = pcbnew.ToMM
    return q(x.GetX()) - OX, q(x.GetY()) - OY, q(x.GetRight()) - OX, q(x.GetBottom()) - OY


F, I1, I2, B = pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu


def place():
    nl = netlist()
    if os.path.exists(PCB):
        os.remove(PCB)
    b = pcbnew.NewBoard(PCB)
    b.SetCopperLayerCount(4)
    b.SetLayerType(I1, pcbnew.LT_POWER); b.SetLayerType(I2, pcbnew.LT_POWER)
    ds = b.GetDesignSettings()
    ds.SetBoardThickness(mm(1.6))
    for n in sorted(set(nl.values())):
        b.Add(pcbnew.NETINFO_ITEM(b, n))
    fps = {}
    for p in design.PARTS:
        l, n = p["fp"].split(":")
        f = pcbnew.FootprintLoad(os.path.join(KI if l == LIB else FP_DIR, l + ".pretty"), n)
        f.SetFPID(pcbnew.LIB_ID(l, n))
        f.SetReference(p["ref"]); f.SetValue(p["value"])
        f.SetPath(pcbnew.KIID_PATH(f"/{U('sym', p['ref'])}"))
        for k in ("LCSC", "MPN"):
            f.SetField(k, p[k.lower()]); f.GetFieldByName(k).SetVisible(False)
        if p["note"]:
            f.SetField("Note", p["note"]); f.GetFieldByName("Note").SetVisible(False)
        f.SetDNP(p["dnp"])
        if p["kind"] in ("TestPoint", "MountingHole"):
            f.SetExcludedFromBOM(True); f.SetExcludedFromPosFiles(True)
        elif p["hand"]:
            f.SetExcludedFromPosFiles(True)
        for pad in f.Pads():
            k = nl.get((p["ref"], pad.GetNumber()))
            if k:
                pad.SetNet(b.FindNet(k))
        if p["ref"] == "J1":
            for pad in f.Pads():
                pad.SetLocalThermalSpokeWidthOverride(mm(1.5))
        b.Add(f)
        fps[p["ref"]] = f
    taken = []

    def put(r, x, y, a):
        fps[r].SetPosition(V(x, y)); fps[r].SetOrientationDegrees(a)
        return court(fps[r])

    def hits(c, m):
        return (c[0] < .4 or c[1] < .4 or c[2] > W - .4 or c[3] > H - .4 or
                any(c[0] < t[2] + m and c[2] > t[0] - m and c[1] < t[3] + m and c[3] > t[1] - m for t in taken))
    for r, (x, y, a) in FIX.items():
        c = put(r, x, y, a)
        o = [k for k, t in zip(FIX, taken) if c[0] < t[2] and c[2] > t[0] and c[1] < t[3] and c[3] > t[1]]
        if o:
            print("OVERLAP", r, o)
        taken.append(c)
    for r, x, y, a in WISH:
        best = None
        c0 = put(r, x, y, a)
        for m in (.3, .02):
            cand = sorted(((i * i + j * j) ** .5 * .25, i * .25, j * .25) for i in range(-40, 41) for j in range(-40, 41))
            for d, dx, dy in cand:
                c = (c0[0] + dx, c0[1] + dy, c0[2] + dx, c0[3] + dy)
                if not hits(c, m):
                    best = (d, dx, dy); break
            if best and best[0] < 4:
                break
        assert best, r
        taken.append(put(r, x + best[1], y + best[2], a))
        if best[0] > 2:
            print(f"{r} moved {best[0]:.1f} mm")
    miss = {p["ref"] for p in design.PARTS} - set(FIX) - {w[0] for w in WISH}
    assert not miss, miss

    s = pcbnew.PCB_SHAPE(b)
    s.SetShape(pcbnew.SHAPE_T_RECT); s.SetStart(V(0, 0)); s.SetEnd(V(W, H)); s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(.1))
    b.Add(s)
    # copper areas
    m = .5
    zone(b, "GND", [F, I1, B], rect(m, m, W - m, H - m), 0, "GND")
    zone(b, "/+12V_IN", [F, B], [(1, 12.8), (8.7, 12.8), (8.7, .8), (18.3, .8), (18.3, 12.3), (11.4, 12.3), (11.4, 17.8), (1, 17.8)], 5, "12V_IN", True)
    raw = [(19.2, .8), (26.5, .8), (26.5, 7), (19.6, 7), (19.6, 12), (26.4, 12), (26.4, 18.8), (22.6, 19.5), (22.6, 21), (22, 21), (22, 22.35), (21.45, 22.35),
           (21.45, 25.4), (19.85, 25.4), (19.85, 21.4), (12, 21.4), (12, 13), (19.2, 13)]
    zone(b, "/+12V_RAW", [F], raw, 6, "12V_RAW", True)
    zone(b, "/+12V_RAW", [I2, B], [(12, 13), (19, 13), (19, 1), (26.5, 1), (26.5, 19.5), (22.4, 20), (22.4, 25.7), (19.7, 25.7), (19.7, 21), (12, 21)], 6, "12V_RAW_HEAT", True)
    zone(b, "/+12V_PROT", [I2], rect(23, 20.6, 95, 38), 4, "12V_PROT_PLANE", True)
    zone(b, "/+12V_PROT", [F], [(20.55, 25.55), (21.6, 25.55), (21.6, 22), (98, 22), (98, 29.8), (30, 29.8), (30, 36.6), (25, 36.6), (25, 33), (20.55, 33)], 4, "12V_PROT", True)
    for i, x in enumerate(FANX):
        zone(b, f"/+12V_FAN{i + 1}", [F], [(x - 7.6, 14.5), (x - 2.3, 14.5), (x - 2.3, 3.2), (x - .2, 3.2), (x - .2, 12.8), (x + 3.1, 12.8),
                                         (x + 3.1, 18.4), (x - .7, 18.4), (x - .7, 20.6), (x - 2, 20.6), (x - 2.4, 19.4), (x - 7.6, 19.4)], 7, f"FAN{i + 1}", True)
    # 3V3 fills the lower inner plane and runs up the right edge to the fan inputs
    zone(b, "/+3V3", [I2], [(m, 38.6), (95.6, 38.6), (95.6, 20), (28.4, 20), (28.4, 8.5), (W - m, 8.5), (W - m, H - m), (m, H - m)], 3, "3V3_PLANE")
    # vias that carry current or heat
    for x, y in ((24.5, 26), (24.5, 28.6), (23, 26), (23, 28.6), (29, 29.2), (24, 32)):
        try_via(b, x, y, "/+12V_PROT")
    for x in FANX:
        for dx in (-1.6, .1, 1.8):
            for y in (25.6, 27.4):
                try_via(b, x + dx, y, "/+12V_PROT")
    # the gate track splits this net's top pour, so the bottom one carries it past
    n = [try_via(b, 20 + i, y, "/+12V_RAW") for i in range(7) for y in (1.5, 6.3)]
    n += [try_via(b, 12.8 + 1.7 * i, 13.7 + 1.7 * k, "/+12V_RAW") for i in range(8) for k in range(5)
          if not (12.8 + 1.7 * i > 21.8 and 13.7 + 1.7 * k > 18.2)]
    print("input vias:", sum(n))
    for x, y in ((9.4, 2), (9.4, 4), (9.4, 9), (9.4, 11.5), (17.4, 4), (17.4, 9), (17.4, 6.6), (12, 11.7), (15, 11.7)):
        try_via(b, x, y, "/+12V_IN")
    # U1's ground pins run inward to its ground pad
    for y in (24.25, 24.75, 25.25):
        track(b, 18.09, y, 18.9, y, "GND", .24)
    track(b, 19.25, 25.91, 19.25, 25.1, "GND", .24); track(b, 19.25, 22.09, 19.25, 23, "GND", .24)
    track(b, 19.75, 22.09, 19.25, 22.09, "GND", .24)
    isolate(b)
    hand_routes(b, fps)
    fanout(b)
    # heat path under the fan eFuses; 0.3 mm holes stay in the fab's lowest price band
    for x in FANX:
        for d in (-.5, .5):
            via(b, x - 2.2 + d, 21, "GND", .5, .3)
        track(b, x - 2.95, 20.05, x - 2.95, 21, "GND", .25)
    # legends
    text(b, "FANPICO-0400Z_K80 REV B", 56, 65.5, 1.5)
    text(b, "DRAFT: NOT BENCH TESTED", 56, 68, 1)
    labels(b)
    pcbnew.SaveBoard(PCB, b)
    refs(b)
    pcbnew.SaveBoard(PCB, b)
    gen_sch.project()  # NewBoard resets the project file
    export(b)


def export(b):
    # The router treats a pour as connected even where tracks cut it up, so it
    # only gets the inner planes; outer pours are filled round its tracks.
    for z in list(b.Zones()):
        if z.GetIsRuleArea():
            z.SetDoNotAllowTracks(True)
            continue
        if z.IsOnLayer(F) or z.IsOnLayer(B):
            keep = [l for l in (I1, I2) if z.IsOnLayer(l)]
            if keep:
                ls = pcbnew.LSET()
                for l in keep:
                    ls.AddLayer(l)
                z.SetLayerSet(ls)
            else:
                b.Remove(z)
    print("dsn", pcbnew.ExportSpecctraDSN(b, f"{TMP}/board.dsn"))


def again():
    """Export the routed board, so a second router run can finish it."""
    export(pcbnew.LoadBoard(PCB))


def try_via(b, x, y, net):
    """Add a via unless it would touch another net's pad."""
    c = V(x, y)
    for f in b.GetFootprints():
        for p in f.Pads():
            if p.GetEffectiveShape(F).Collide(c, mm(.3 + (.27 if p.GetNetname() != net else -.1))) if p.IsOnLayer(F) or p.HasHole() else False:
                return False
    via(b, x, y, net)
    return True


def track(b, x0, y0, x1, y1, net, w, layer=F):
    t = pcbnew.PCB_TRACK(b)
    t.SetStart(V(x0, y0)); t.SetEnd(V(x1, y1)); t.SetWidth(mm(w)); t.SetLayer(layer); t.SetNet(b.FindNet(net)); t.SetLocked(True)
    b.Add(t)


def isolate(b):
    """Keep every copper area and via away from the Cubix side of U35."""
    z = pcbnew.ZONE(b)
    z.SetIsRuleArea(True)
    ls = pcbnew.LSET()
    for l in (F, I1, I2, B):
        ls.AddLayer(l)
    z.SetLayerSet(ls)
    z.SetZoneName("CUBIX_SIDE")
    z.SetDoNotAllowCopperPour(True); z.SetDoNotAllowVias(True); z.SetDoNotAllowTracks(False)
    z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
    o = z.Outline()
    o.NewOutline()
    for x, y in rect(7.8, 90, 21.8, 99.6):
        o.Append(V(x, y))
    b.Add(z)


def hand_routes(b, fps):
    """Short routes the autorouter tends to box in."""
    def at(r, n):
        p = [k for k in fps[r].Pads() if k.GetNumber() == str(n)][0].GetPosition()
        return pcbnew.ToMM(p.x) - OX, pcbnew.ToMM(p.y) - OY

    def path(net, w, *pts, layer=F):
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            track(b, x0, y0, x1, y1, net, w, layer)
    # current-limit pin tied to the supply, inside the package outline
    for r, net in [(f"U2{i}", "/+3V3") for i in range(1, 5)] + [("U34", "/+5V")]:
        (x1, y1), (x5, y5) = at(r, 1), at(r, 5)
        m = (x1 + x5) / 2
        path(net, .3, (x1, y1), (m, y1), (m, y5), (x5, y5))
    # the Cubix side of the optocoupler: nothing else may pass here
    for net, w, a, k in (("/CUBIX_IN_P", .3, at("J5", 1), at("R67", 1)), ("/CUBIX_IN_N", .3, at("J5", 2), at("R68", 2))):
        path(net, w, a, (a[0], k[1]), k)
    for net, a, k in (("/CUBIX_IN_A", at("R67", 2), at("U35", 1)), ("/CUBIX_IN_K", at("R68", 1), at("U35", 2))):
        path(net, .3, a, (a[0], k[1]), k)
    # buffer supply and enables, under the package
    (x1, y1), (x4, y4), (x14, y14), (x13, y13), (x10, y10) = (at("U6", n) for n in (1, 4, 14, 13, 10))
    l, r = x1 + 1.35, x14 - 1.35
    path("/+5V", .3, (x4, y4), (l, y4), (l, y1), (r, y14), (r, y10), (x10, y10))
    path("/+5V", .3, (x1, y1), (l, y1)); path("/+5V", .3, (x14, y14), (r, y14)); path("/+5V", .3, (x13, y13), (r, y13))
    # tach inputs, on the bottom from the connector to the two resistors
    for i, x in enumerate(FANX):
        net = f"/TACH{i + 1}"
        j, a, c = at(f"J1{i + 1}", 3), at(f"R{18 + 6 * i}", 2), at(f"R{19 + 6 * i}", 1)
        v = (min(a[0], c[0]) - 1, (a[1] + c[1]) / 2)
        path(net, .25, j, (j[0], j[1] + 1.4), (v[0], j[1] + 1.4 + abs(v[0] - j[0])), v, layer=B)
        via(b, *v, net)
        path(net, .25, a, (v[0], a[1]), v); path(net, .25, c, (v[0], c[1]), v)


def fanout(b):
    """Tie every surface pad on GND, 3V3 and protected 12 V to its inner plane."""
    q = pcbnew.ToMM
    pads, done = [], 0
    for f in b.GetFootprints():
        for p in f.Pads():
            x = p.GetBoundingBox()
            pads.append((q(x.GetX()) - OX, q(x.GetY()) - OY, q(x.GetRight()) - OX, q(x.GetBottom()) - OY, p.GetNetname(), p, f))
    vias, segs = [], []
    for t in b.GetTracks():
        s, e = t.GetStart(), t.GetEnd()
        if t.Type() == pcbnew.PCB_VIA_T:
            vias.append((q(s.x) - OX, q(s.y) - OY, t.GetNetname()))
        else:
            k = max(1, int(q(t.GetLength()) / .1))
            segs += [(q(s.x + (e.x - s.x) * i / k) - OX, q(s.y + (e.y - s.y) * i / k) - OY, t.GetNetname(), q(t.GetWidth()))
                     for i in range(k + 1)]

    def gap(x, y, r):
        return (max(r[0] - x, 0, x - r[2]) ** 2 + max(r[1] - y, 0, y - r[3]) ** 2) ** .5
    for r in pads:
        x0, y0, x1, y1, net, p, f = r
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        if p.GetAttribute() != pcbnew.PAD_ATTRIB_SMD or not p.IsOnLayer(F) or not p.GetNumber():
            continue
        if net == "/+3V3" and (cy < 9.5 or 19.4 < cy < 40 or cy < 40 and cx < 30) or net == "/+12V_PROT" and not (24 < cx < 94 and 21.4 < cy < 37) or net not in ("GND", "/+3V3", "/+12V_PROT"):
            continue
        if f.GetReference() == "U1" and net == "GND" or f.GetReference()[:2] == "U1" and p.GetNumber() == "8" or f.GetReference()[:2] == "U1" and p.GetNumber() == "9":
            continue
        w = min(.4, x1 - x0, y1 - y0)
        best = None
        for d in [i * .1 for i in range(5, 24)]:
            for k in range(16):
                a = k * 3.14159265 / 8
                vx, vy = round(cx + d * math.cos(a), 3), round(cy + d * math.sin(a), 3)
                if not (.8 < vx < W - .8 and .8 < vy < H - .8):
                    continue
                if gap(vx, vy, r) < .33 and p.GetNumber():      # keep the hole off the solder pad
                    continue
                if any(gap(vx, vy, o) < (.33 if o[4] == net and net else .52) for o in pads if o is not r):
                    continue
                if any(((vx - u) ** 2 + (vy - v) ** 2) ** .5 < (.6 if n == net else .82) for u, v, n in vias):
                    continue
                pts = [(cx + (vx - cx) * t / 12, cy + (vy - cy) * t / 12) for t in range(13)]
                if any(gap(px, py, o) < w / 2 + .21 for px, py in pts for o in pads if o[4] != net):
                    continue
                if any(((px - u) ** 2 + (py - v) ** 2) ** .5 < .3 + w / 2 + .21 for px, py in pts for u, v, n in vias if n != net):
                    continue
                if any(n != net and (((px - u) ** 2 + (py - v) ** 2) ** .5 < w / 2 + ww / 2 + .21) for px, py in pts + [(vx, vy)] for u, v, n, ww in segs):
                    continue
                if any(n != net and (((vx - u) ** 2 + (vy - v) ** 2) ** .5 < .3 + ww / 2 + .21) for u, v, n, ww in segs):
                    continue
                best = (vx, vy, pts); break
            if best:
                break
        if not best:
            print("no plane via for", f.GetReference(), p.GetNumber(), net)
            continue
        vx, vy, pts = best
        via(b, vx, vy, net); track(b, cx, cy, vx, vy, net, w)
        vias.append((vx, vy, net)); segs += [(u, v, net, w) for u, v in pts]; done += 1
    print("plane vias:", done)


def refs(b):
    """Give each reference a readable free spot beside its part."""
    q = pcbnew.ToMM
    fps = list(b.GetFootprints())
    pads = []
    for f in fps:
        for p in f.Pads():
            x = p.GetBoundingBox()
            pads.append((q(x.GetX()), q(x.GetY()), q(x.GetRight()), q(x.GetBottom())))
        for g in f.GraphicalItems():
            if g.GetLayer() == pcbnew.F_SilkS:
                x = g.GetBoundingBox()
                r = (q(x.GetX()), q(x.GetY()), q(x.GetRight()), q(x.GetBottom()))
                if (r[2] - r[0]) * (r[3] - r[1]) < 12:
                    pads.append(r)
                elif g.GetShape() == pcbnew.SHAPE_T_RECT:   # an outline: its four edges
                    x0, y0, x1, y1 = r
                    pads += [(x0, y0, x1, y0 + .2), (x0, y1 - .2, x1, y1), (x0, y0, x0 + .2, y1), (x1 - .2, y0, x1, y1)]
    for d in b.GetDrawings():
        if d.GetLayer() == pcbnew.F_SilkS:
            x = d.GetBoundingBox(); pads.append((q(x.GetX()), q(x.GetY()), q(x.GetRight()), q(x.GetBottom())))
    lost = []
    for f in sorted(fps, key=lambda f: -f.GetArea()):
        f.Value().SetVisible(False)
        t = f.Reference(); t.SetLayer(pcbnew.F_SilkS)
        s = .8
        t.SetTextSize(pcbnew.VECTOR2I(mm(s), mm(s))); t.SetTextThickness(mm(.12)); t.SetKeepUpright(True)
        c = court(f); cx, cy = (c[0] + c[2]) / 2, (c[1] + c[3]) / 2
        w, h = len(f.GetReference()) * .72 + .1, .95
        opts = []
        for a, (tw_, th) in ((0, (w, h)), (90, (h, w))):
            for k in (0, -.8, .8, -1.6, 1.6):
                opts += [(cx + k, c[1] - th / 2 + .15, a), (cx + k, c[3] + th / 2 - .15, a),
                         (c[0] - tw_ / 2 + .15, cy + k, a), (c[2] + tw_ / 2 - .15, cy + k, a)]
        if (c[2] - c[0]) > 7:
            opts.insert(0, (cx, cy, 0))
        for x, y, a in opts:
            tw_, th = (w, h) if a == 0 else (h, w)
            r = (x + OX - tw_ / 2, y + OY - th / 2, x + OX + tw_ / 2, y + OY + th / 2)
            if r[0] < OX + .6 or r[1] < OY + .6 or r[2] > OX + W - .6 or r[3] > OY + H - .6:
                continue
            if not any(r[0] < p[2] + .1 and r[2] > p[0] - .1 and r[1] < p[3] + .1 and r[3] > p[1] - .1 for p in pads):
                t.SetPosition(V(x, y)); t.SetTextAngleDegrees(a); pads.append(r)
                break
        else:
            t.SetLayer(pcbnew.F_Fab); t.SetPosition(V(cx, cy)); lost.append(f.GetReference())
    print("references kept off the silkscreen:", len(lost), lost)


def labels(b):
    """Say what each connector is, beside it."""
    text(b, "+12V", 4.6, 12, .8); text(b, "GND", 4.6, 25, .8)
    for i, x in enumerate(FANX):
        text(b, f"FAN {i + 1}", x - 6.6 if i else x - 6.8, 4.2, 1, ang=90)
        text(b, f"FAN {i + 1}", x + 1, 37.8, .8)
    for i, x in enumerate((31.5, 44.5, 57.5, 70.5)):
        text(b, f"K80-{i + 1}", x, 98.9, 1)
    text(b, "SSR+  SSR-  ARM  GND", 84.8, 98.9, .8)
    text(b, "CUBIX 12V", 12.2, 98.9, .8)
    text(b, "INPUT", 8, 34, .8); text(b, "PROBES", 32, 69.4, .8)
    text(b, "LCD: 3V3 GND CS RST DC MOSI SCK LED", 82, 72, .8)
    text(b, "FIT U2 OR U3, NEVER BOTH", 8.6, 59.2, .8)


def stackup():
    """Write 2 oz outer and 1 oz inner copper into the board file.

    The Gerber job file repeats these figures to the fabricator.  KiCad's
    Python interface can't set them, so this edits the saved file.
    """
    s = open(PCB).read()
    if "(stackup" in s:
        return
    cu = lambda n, t: f'(layer "{n}" (type "copper") (thickness {t}))'
    di = lambda i, k, t: (f'(layer "dielectric {i}" (type "{k}") (thickness {t}) (material "FR4") '
                          f'(epsilon_r 4.4) (loss_tangent 0.02))')
    rows = ['(layer "F.SilkS" (type "Top Silk Screen") (color "White"))', '(layer "F.Paste" (type "Top Solder Paste"))',
            '(layer "F.Mask" (type "Top Solder Mask") (color "Red") (thickness 0.01))',
            cu("F.Cu", .07), di(1, "prepreg", .2), cu("In1.Cu", .035), di(2, "core", .97), cu("In2.Cu", .035),
            di(3, "prepreg", .2), cu("B.Cu", .07),
            '(layer "B.Mask" (type "Bottom Solder Mask") (color "Red") (thickness 0.01))', '(layer "B.Paste" (type "Bottom Solder Paste"))',
            '(layer "B.SilkS" (type "Bottom Silk Screen") (color "White"))', '(copper_finish "ENIG")', "(dielectric_constraints no)"]
    assert s.count("(setup") == 1
    with open(PCB, "w") as f:
        f.write(s.replace("(setup", "(setup (stackup " + "\n".join(rows) + ")", 1))
    pcbnew.SaveBoard(PCB, pcbnew.LoadBoard(PCB))


def finish():
    b = pcbnew.LoadBoard(PCB)
    assert pcbnew.ImportSpecctraSES(b, os.environ.get("SES", f"{TMP}/board.ses"))
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    pcbnew.SaveBoard(PCB, b)
    stackup()
    b.BuildConnectivity()
    print("unrouted:", b.GetConnectivity().GetUnconnectedCount(False), "tracks:", len(b.GetTracks()))


if __name__ == "__main__":
    {"place": place, "finish": finish, "again": again}[sys.argv[1]]()
