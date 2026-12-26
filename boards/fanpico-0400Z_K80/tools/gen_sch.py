"""Generate the 0400Z_K80 schematic and project file from design.py.
SPDX-License-Identifier: GPL-3.0-or-later

Every pin gets a short wire and a net label, so the drawing reads block by
block.  UUIDs are derived from references, so a rerun changes only what the
design changed.
"""
import json
import os
import re

import design
import gen_lib
from gen_lib import KI, LIB, U, esc

NAME = "fanpico-0400Z_K80"
SYMDIR = "/usr/share/kicad/symbols"
LIBS = {k: "Device" for k in "R C C_Polarized LED D D_Schottky D_Zener D_TVS Fuse".split()}
LIBS.update(Q_PMOS_GDS="Transistor_FET", Q_NMOS_GSD="Transistor_FET", BAT54A="Diode", BAT54S="Diode",
            SW_Push="Switch", Screw_Terminal_01x02="Connector", TestPoint="Connector",
            MountingHole="Mechanical", Conn_01x02="Connector_Generic", Conn_01x03="Connector_Generic", Conn_01x04="Connector_Generic",
            Conn_01x09="Connector_Generic", PWR_FLAG="power", GND="power")
LIBS["SRV05-4"] = "Power_Protection"
LIBS["TLP290"] = "Isolator"
FLAGS = {"12 V INPUT": ["+12V_IN", "+12V_RAW", "GND"], "5 V REG": ["+12V_BUCK"], "CONTROLLER": ["+5V_MCU", "+5V_WIFI"]}
G = 2.54
PAGE = (841, 594)


# ---------------------------------------------------------------- s-expressions
def parse(s):
    stack, cur = [], []
    for t in re.finditer(r'\(|\)|"(?:\\.|[^"\\])*"|[^\s()"]+', s):
        t = t.group()
        if t == "(":
            stack.append(cur); cur = []
        elif t == ")":
            stack[-1].append(cur); cur = stack.pop()
        else:
            cur.append(t)
    return cur


def dump(x):
    return x if isinstance(x, str) else "(" + " ".join(map(dump, x)) + ")"


_cache = {}


def lib_symbol(kind):
    """Return (lib id, s-expression with the full name) for one kind."""
    if kind in _cache:
        return _cache[kind]
    if kind in gen_lib.SYMS:
        lid = f"{LIB}:{kind}"
        r = lid, parse(gen_lib.symbol(kind, LIB + ":"))[0]
    else:
        lid = f"{LIBS[kind]}:{kind}"
        if LIBS[kind] not in _cache:
            _cache[LIBS[kind]] = parse(open(f"{SYMDIR}/{LIBS[kind]}.kicad_sym").read())[0]
        sym = next(e for e in _cache[LIBS[kind]] if e[0] == "symbol" and e[1] == f'"{kind}"')
        assert not any(e[0] == "extends" for e in sym if isinstance(e, list)), kind
        r = lid, [sym[0], f'"{lid}"'] + sym[2:]
    _cache[kind] = r
    return r


def geometry(kind):
    """Pins as (number, x, y, outward direction) in sheet axes, and the body box."""
    pins, xs, ys = [], [], []

    def walk(e):
        if e[0] == "pin":
            at = next(k for k in e if isinstance(k, list) and k[0] == "at")
            num = next(k for k in e if isinstance(k, list) and k[0] == "number")[1].strip('"')
            x, y, a = map(float, at[1:4])
            pins.append((num, x, -y, {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}[int(a)]))
            xs.append(x); ys.append(-y)
        elif e[0] in ("start", "end", "xy", "center"):
            xs.append(float(e[1])); ys.append(-float(e[2]))
        elif e[0] not in ("property",):
            for k in e:
                if isinstance(k, list):
                    walk(k)
    walk(lib_symbol(kind)[1])
    return pins, (min(xs), min(ys), max(xs), max(ys))


def snap(v):
    return round(v / G) * G


def tw(t, s=1.27):
    return len(t) * s * .95


class Sheet:
    def __init__(s):
        s.o, s.kinds, s.k = [], [], 0
        s.root = U("sheet")

    def u(s):
        s.k += 1
        return f'(uuid "{U("item", s.k)}")'

    def text(s, t, x, y, sz=1.27, bold=False, just="left"):
        s.o.append(f'(text "{esc(t)}" (exclude_from_sim no) (at {x:g} {y:g} 0) (effects (font (size {sz} {sz})'
                   f'{" (bold yes)" if bold else ""}) (justify {just} bottom)) {s.u()})')

    def box(s, x, y, w, h):
        s.o.append(f'(rectangle (start {x:g} {y:g}) (end {x + w:g} {y + h:g}) (stroke (width 0.2) (type default)) (fill (type none)) {s.u()})')

    def sym(s, kind, ref, value, x, y, props, dnp=False, horiz=False, power=False):
        lid, sx = lib_symbol(kind)
        if kind not in s.kinds:
            s.kinds.append(kind)
        pins, (x0, y0, x1, y1) = geometry(kind)
        if power:
            rx, ry, vx, vy = x, y, x + 1, y + (5 if kind == "GND" else -3.5)
        elif horiz or kind in gen_lib.SYMS or len(pins) != 2 or kind in ("SW_Push", "Screw_Terminal_01x02"):
            rx, ry, vx, vy = x + x0, y + y0 - 3.4, x + x0, y + y0 - 1.4
            if kind == "TestPoint":
                rx, ry, vx, vy = x + 2, y - 2.6, x + 2, y - .6
        else:
            rx, ry, vx, vy = x + 2.6, y - .7, x + 2.6, y + 1.5
        fl = lambda hide: " (hide yes)" if hide else ""
        o = [f'(symbol (lib_id "{lid}") (at {x:g} {y:g} 0) (unit 1) (exclude_from_sim no) (in_bom {"no" if power or kind in ("TestPoint", "MountingHole") else "yes"}) '
             f'(on_board yes) (dnp {"yes" if dnp else "no"}) (uuid "{U("sym", ref)}")',
             f'(property "Reference" "{ref}" (at {rx:g} {ry:g} 0) (effects (font (size 1.27 1.27)) (justify left){fl(power)}))',
             f'(property "Value" "{esc(value)}" (at {vx:g} {vy:g} 0) (effects (font (size 1.27 1.27)) (justify left){fl(power)}))']
        for k, v in props.items():
            o.append(f'(property "{k}" "{esc(v)}" (at {x:g} {y:g} 0) (effects (font (size 1.27 1.27)) (hide yes)))')
        for n, *_ in pins:
            o.append(f'(pin "{n}" (uuid "{U("pin", ref, n)}"))')
        o.append(f'(instances (project "{NAME}" (path "/{s.root}" (reference "{ref}") (unit 1)))))')
        s.o.append("\n".join(o))
        return pins

    def pin(s, x, y, d, net, seq):
        if net is None:
            s.o.append(f'(no_connect (at {x:g} {y:g}) {s.u()})')
            return
        ex, ey = x + d[0] * G, y + d[1] * G
        s.o.append(f'(wire (pts (xy {x:g} {y:g}) (xy {ex:g} {ey:g})) (stroke (width 0) (type default)) {s.u()})')
        if net == "GND" and d == (0, 1):
            s.sym("GND", f"#PWR{seq():03d}", "GND", ex, ey, {}, power=True)
            return
        ang, j = {(-1, 0): (180, "right"), (1, 0): (0, "left"), (0, -1): (90, "left"), (0, 1): (270, "right")}[d]
        s.o.append(f'(label "{net}" (at {ex:g} {ey:g} {ang}) (effects (font (size 1.27 1.27)) (justify {j} bottom)) {s.u()})')


def cell(p):
    """Size of a part with its labels: (left, up, right, down) from the origin."""
    pins, (x0, y0, x1, y1) = geometry(p["kind"])
    l, t, r, b = x0, y0, x1, y1
    for n, x, y, d in pins:
        net = p["pins"].get(n)
        L = 0 if net is None else G + (3 if net == "GND" and d == (0, 1) else tw(net) + 1)
        l, r = min(l, x + d[0] * L), max(r, x + d[0] * L)
        t, b = min(t, y + d[1] * L), max(b, y + d[1] * L)
    vert = p["kind"] in ("R", "C", "C_Polarized", "Fuse")
    if vert:
        r = max(r, 2.6 + max(tw(p["value"]), tw(p["ref"])))
    elif p["kind"] == "TestPoint":
        t, r, b = t - 1, max(r, 3 + tw(p["value"])), b
    else:
        t, r = t - 5.5, max(r, x0 + tw(p["value"]) + 1)
    return [-l + 1, -t + 1, r + 1.5, b + 1]


def pack(parts, width):
    """Shelf packing.  Returns placements and the height used."""
    rank = lambda p: (0 if len(p["pins"]) > 4 or p["kind"].startswith("Conn") else
                      2 if p["kind"] in ("R", "C", "C_Polarized", "Fuse") else 1)
    out, x, y = [], 0, 0
    row, rowu, rowd = [], 0, 0

    def flush():
        nonlocal x, y, row, rowu, rowd
        if row:
            for p, px, c in row:
                out.append((p, px, y + rowu))
            y += rowu + rowd
        x, row, rowu, rowd = 0, [], 0, 0
    last = None
    for p in sorted(parts, key=lambda p: (rank(p), -len(p["pins"]) if rank(p) == 0 else 0)):
        c = cell(p)
        if x + c[0] + c[2] > width or (rank(p) == 2 and last != 2):
            flush()
        last = rank(p)
        row.append((p, x + c[0], c)); x += c[0] + c[2]
        rowu, rowd = max(rowu, c[1]), max(rowd, c[3])
    flush()
    return out, y


def project():
    pro = {
        "board": {"design_settings": {
            "defaults": {}, "rules": {
                "min_clearance": 0.2, "min_track_width": 0.2, "min_via_diameter": 0.45, "min_via_annular_width": 0.1,
                "min_through_hole_diameter": 0.3, "min_hole_clearance": 0.25, "min_hole_to_hole": 0.25,
                "min_copper_edge_clearance": 0.3, "min_silk_clearance": 0.0, "min_text_height": 0.6,
                "min_text_thickness": 0.08, "solder_mask_to_copper_clearance": 0.0, "min_connection": 0.0,
                "min_resolved_spokes": 1},
            "rule_severities": {"lib_footprint_mismatch": "warning", "lib_footprint_issues": "warning"}}},
        "erc": {"rule_severities": {}},
        "meta": {"filename": NAME + ".kicad_pro", "version": 3},
        "net_settings": {
            "classes": [
                {"name": "Default", "clearance": .2, "track_width": .25, "via_diameter": .6, "via_drill": .3,
                 "priority": 2147483647, "wire_width": 6, "bus_width": 12, "line_style": 0,
                 "diff_pair_width": .2, "diff_pair_gap": .25, "diff_pair_via_gap": .25,
                 "microvia_diameter": .3, "microvia_drill": .1, "pcb_color": "rgba(0, 0, 0, 0.000)",
                 "schematic_color": "rgba(0, 0, 0, 0.000)"},
                {"name": "Isolated", "clearance": .2, "track_width": .3, "via_diameter": .6, "via_drill": .3, "priority": 1,
                 "pcb_color": "rgba(0, 0, 0, 0.000)", "schematic_color": "rgba(0, 0, 0, 0.000)"},
                {"name": "Power", "clearance": .2, "track_width": .4, "via_diameter": .6, "via_drill": .3, "priority": 0,
                 "pcb_color": "rgba(0, 0, 0, 0.000)", "schematic_color": "rgba(0, 0, 0, 0.000)"}],
            "meta": {"version": 4},
            "netclass_patterns": [{"netclass": "Isolated", "pattern": "/CUBIX_IN*"}] + [{"netclass": "Power", "pattern": p} for p in ("+12V*", "+5V*", "/+12V*", "/+5V*")]},
        "schematic": {"legacy_lib_dir": "", "legacy_lib_list": []}, "sheets": [[U("sheet"), "Root"]], "text_variables": {}}
    with open(os.path.join(KI, NAME + ".kicad_pro"), "w") as f:
        json.dump(pro, f, indent=2); f.write("\n")
    with open(os.path.join(KI, NAME + ".kicad_dru"), "w") as f:
        f.write('(version 1)\n(rule "Cubix sense input stays isolated"\n'
                '  (condition "A.NetClass == \'Isolated\' && B.NetClass != \'Isolated\'")\n'
                '  (constraint clearance (min 1.2mm)))\n')


def main():
    gen_lib.write()
    s = Sheet()
    n = [0]

    def seq():
        n[0] += 1
        return n[0]
    blocks = {}
    for p in design.PARTS:
        blocks.setdefault(p["block"], []).append(p)
    # three columns; each block takes the column's width
    cols = [(15, 262, ("12 V", "5 V", "CONTR")), (287, 262, ("FAN",)), (559, 266, ("1-WIRE", "LCD", "FAULT", "SAFE", "CUBIX", "TEST"))]
    s.text("FANPICO-0400Z_K80 REV B: four-fan carrier for four Tesla K80 cards. NOT YET BUILT OR BENCH TESTED.", 15, 18, 3.5, True)
    for cx, cw, keys in cols:
        y = 20
        for key in keys:
            for b, parts in blocks.items():
                if not b.startswith(key):
                    continue
                fl = next((v for k, v in FLAGS.items() if b.startswith(k)), [])
                parts = parts + [dict(ref=f"#FLG{x}", kind="PWR_FLAG", value="PWR_FLAG", pins={"1": x}, flag=1) for x in fl]
                pl, h = pack(parts, cw - 6)
                s.box(cx, y, cw, h + 10)
                s.text(b, cx + 2, y + 5.5, 2.5, True)
                for p, px, py in pl:
                    x0, y0 = snap(cx + 3 + px), snap(y + 9 + py)
                    if p.get("flag"):
                        k = f"#FLG{seq():03d}"
                        pins = s.sym("PWR_FLAG", k, "PWR_FLAG", x0, y0, {}, power=True)
                    else:
                        pr = {"Footprint": p["fp"], "Datasheet": "", "LCSC": p["lcsc"], "MPN": p["mpn"]}
                        if p["note"]:
                            pr["Note"] = p["note"]
                        pins = s.sym(p["kind"], p["ref"], p["value"], x0, y0, pr, p["dnp"],
                                     horiz=p["kind"] in ("LED", "D", "D_Schottky", "D_Zener", "D_TVS"))
                        assert {i[0] for i in pins} == set(p["pins"]), (p["ref"], {i[0] for i in pins} ^ set(p["pins"]))
                    for num, x, yy, d in pins:
                        s.pin(x0 + x, y0 + yy, d, p["pins"][num], seq)
                y += h + 13
        print("column", cx, "ends at", round(y), "of", PAGE[1])
    syms = "\n".join(dump(lib_symbol(k)[1]) for k in s.kinds)
    with open(os.path.join(KI, NAME + ".kicad_sch"), "w") as f:
        f.write(f'(kicad_sch (version 20250114) (generator "gen_sch") (generator_version "9.0") (uuid "{s.root}") (paper "A1")\n'
                f'(title_block (title "FANPICO-0400Z_K80") (date "2026-12-26") (rev "B") (company "Draft, not built or bench tested") '
                f'(comment 1 "Generated by tools/gen_sch.py from tools/design.py") (comment 2 "GPL-3.0-or-later"))\n'
                f'(lib_symbols\n{syms}\n)\n' + "\n".join(s.o) +
                f'\n(sheet_instances (path "/" (page "1")))\n(embedded_fonts no)\n)\n')
    project()


if __name__ == "__main__":
    main()
