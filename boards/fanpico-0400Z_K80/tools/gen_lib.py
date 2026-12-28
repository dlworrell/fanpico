"""Generate the FANPICO_0400Z symbol and footprint libraries.
SPDX-License-Identifier: GPL-3.0-or-later

Footprint sources: TI drawing RGE0024M (SLVSEI3), Pololu D36V28Fx drawing,
Waveshare RP2350-Zero drawing, Seeed XIAO ESP32C3 footprint.  Millimetres.
"""
import os
import uuid

KI = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "kicad")
LIB = "FANPICO_0400Z"
I, O, B, P, W, WO, OC, N = ("input", "output", "bidirectional", "passive", "power_in", "power_out",
                            "open_collector", "no_connect")

# name: (reference prefix, left pins, right pins, description, datasheet); None is a gap
SYMS = {
    "TPS259824O": ("U", [("1", "IN", W), ("2", "IN", P), ("3", "IN", P), ("16", "IN", P), ("25", "IN_PAD", P), None,
                         ("6", "EN/UVLO", I), ("7", "ITIMER", P), ("15", "dVdt", P), None,
                         ("10", "RETRY_DLY", P), ("11", "NRETRY", P), ("12", "LDSTRT", P)],
                   [("17", "OUT", WO)] + [(str(n), "OUT", P) for n in range(18, 25)] +
                   [None, ("13", "PG", OC), ("8", "ILIM", P), ("9", "IMON", P), None,
                    ("4", "GND", W), ("5", "GND", P), ("14", "GND", P), ("26", "GND_PAD", P)],
                   "2.7 mOhm eFuse, 16.9 V OVLO, latch-off with RETRY_DLY grounded; two separate thermal pads",
                   "https://www.ti.com/lit/ds/symlink/tps25982.pdf"),
    "D36V28F5": ("U", [("2", "VIN", W), ("1", "EN", I), ("3", "GND", W)], [("5", "VOUT", WO), ("6", "PG", OC), ("4", "GND", P)],
                 "Pololu 5 V 3.2 A step-down module", "https://www.pololu.com/product/3782"),
    "R-78E": ("U", [("1", "VIN", W), ("2", "GND", W)], [("3", "VOUT", P)], "5 V 1 A step-down module (alternate)",
              "https://recom-power.com/pdf/Innoline/R-78E-1.0.pdf"),
    "RP2350_Zero": ("U", [("1", "5V", W), ("2", "GND", W), ("3", "3V3", WO), ("4", "GP29", B), ("5", "GP28", B),
                          ("6", "GP27", B), ("7", "GP26", B), ("8", "GP15", B), ("9", "GP14", B), ("10", "GP13", B),
                          ("11", "GP12", B), ("12", "GP11", B)],
                    [("23", "GP0", B), ("22", "GP1", B), ("21", "GP2", B), ("20", "GP3", B), ("19", "GP4", B),
                     ("18", "GP5", B), ("17", "GP6", B), ("16", "GP7", B), ("15", "GP8", B), ("14", "GP9", B),
                     ("13", "GP10", B)], "Waveshare RP2350-Zero module", "https://www.waveshare.com/wiki/RP2350-Zero"),
    "XIAO_C3": ("U", [("1", "D0", B), ("2", "D1", B), ("3", "D2", B), ("4", "D3", B), ("5", "D4", B), ("6", "D5", B),
                      ("7", "D6/TX", B)],
                [("14", "5V", W), ("13", "GND", W), ("12", "3V3", P), ("11", "D10", B), ("10", "D9", B), ("9", "D8", B),
                 ("8", "D7/RX", B)], "Seeed Studio XIAO ESP32C3 module",
                "https://wiki.seeedstudio.com/XIAO_ESP32C3_Getting_Started/"),
    "AHCT126": ("U", [("1", "1OE", I), ("2", "1A", I), ("4", "2OE", I), ("5", "2A", I), ("10", "3OE", I), ("9", "3A", I),
                      ("13", "4OE", I), ("12", "4A", I)],
                [("14", "VCC", W), ("3", "1Y", O), ("6", "2Y", O), ("8", "3Y", O), ("11", "4Y", O), ("7", "GND", W)],
                "Quad buffer, TTL inputs, 5 V outputs", "https://www.ti.com/lit/ds/symlink/sn74ahct126.pdf"),
    "TPS259540": ("U", [("3", "IN", W), ("4", "IN", P), ("2", "EN/UVLO", I), ("1", "dVdt", P)],
                  [("5", "OUT", WO), ("6", "~{FLT}", OC), ("7", "ILM", P), ("8", "GND", W), ("9", "PAD", P)],
                  "4 A eFuse, latch-off", "https://www.ti.com/lit/ds/symlink/tps2595.pdf"),
    "TPS2553": ("U", [("1", "IN", W), ("3", "EN", I), ("5", "ILIM", P)], [("6", "OUT", WO), ("4", "~{FAULT}", OC), ("2", "GND", W)],
                "Adjustable current-limited switch, -1 latches off", "https://www.ti.com/lit/ds/symlink/tps2553-1.pdf"),
    "TPS3823": ("U", [("5", "VDD", W), ("3", "~{MR}", I), ("4", "WDI", I)], [("1", "~{RESET}", O), ("2", "GND", W)],
                "Supervisor with 1.6 s watchdog", "https://www.ti.com/lit/ds/symlink/tps3823.pdf"),
    "HC74": ("U", [("14", "VCC", W), ("1", "1~{CLR}", I), ("2", "1D", I), ("3", "1CLK", I), ("4", "1~{PRE}", I),
                   ("13", "2~{CLR}", I), ("12", "2D", I), ("11", "2CLK", I), ("10", "2~{PRE}", I)],
             [("5", "1Q", O), ("6", "1~{Q}", O), ("9", "2Q", O), ("8", "2~{Q}", O), ("7", "GND", W)],
             "Dual D flip-flop", "https://www.ti.com/lit/ds/symlink/sn74hc74.pdf"),
    "LVC1G17": ("U", [("5", "VCC", W), ("2", "A", I), ("1", "NC", N)], [("4", "Y", O), ("3", "GND", W)],
                "Schmitt-trigger buffer", "https://www.ti.com/lit/ds/symlink/sn74lvc1g17.pdf"),
}


def esc(s):
    return s.replace('"', "'")


def symbol(name, prefix=""):
    ref, left, right, desc, ds = SYMS[name]
    n = max(len(left), len(right))
    ln = max(len(p[1].replace("~{", "").replace("}", "")) for p in left if p)
    rn = max(len(p[1].replace("~{", "").replace("}", "")) for p in right if p)
    hw = max(5.08, -(-((ln + rn) * 1.1 + 5) / 2 // 1.27) * 1.27)
    hw = round(hw / 2.54 + 0.499) * 2.54
    top = (n - 1) // 2 * 2.54
    y0, y1 = top + 2.54, top - (n - 1) * 2.54 - 2.54
    pr = lambda k, v, x, y, hide: (f'(property "{k}" "{esc(v)}" (at {x:g} {y:g} 0) (effects (font (size 1.27 1.27)) '
                                   f'(justify left){" (hide yes)" if hide else ""}))')
    out = [f'(symbol "{prefix}{name}" (exclude_from_sim no) (in_bom yes) (on_board yes)',
           pr("Reference", ref, -hw, y0 + 1.27 + 1.9, 0), pr("Value", name, -hw, y0 + 1.27, 0),
           pr("Footprint", "", 0, 0, 1), pr("Datasheet", ds, 0, 0, 1), pr("Description", desc, 0, 0, 1),
           f'(symbol "{name}_0_1" (rectangle (start {-hw:g} {y0:g}) (end {hw:g} {y1:g}) (stroke (width 0.254) '
           f'(type default)) (fill (type background))))', f'(symbol "{name}_1_1"']
    for side, pins in ((-1, left), (1, right)):
        for i, p in enumerate(pins):
            if p:
                out.append(f'(pin {p[2]} line (at {side * (hw + 2.54):g} {top - i * 2.54:g} {0 if side < 0 else 180}) '
                           f'(length 2.54) (name "{p[1]}" (effects (font (size 1.27 1.27)))) '
                           f'(number "{p[0]}" (effects (font (size 1.27 1.27)))))')
    return "\n".join(out) + "))"


# ------------------------------------------------------------ footprints
def U(*a):
    return str(uuid.uuid5(uuid.NAMESPACE_URL, "fanpico-0400Z/" + "/".join(map(str, a))))


class FP:
    def __init__(s, name, desc, smd=False):
        s.name, s.k = name, 0
        s.o = [f'(footprint "{name}" (version 20241229) (generator "gen_lib") (layer "F.Cu") (descr "{desc}")',
               f'(attr {"smd" if smd else "through_hole"})']

    def _u(s):
        s.k += 1
        return f'(uuid "{U(s.name, s.k)}")'

    def text(s, kind, t, x, y, layer, sz=1):
        s.o.append(f'(property "{kind}" "{t}" (at {x:g} {y:g} 0) (layer "{layer}") {s._u()} '
                   f'(effects (font (size {sz} {sz}) (thickness {sz * .15:g}))))')

    def label(s, t, x, y, layer="F.SilkS", sz=.8, ang=0):
        s.o.append(f'(fp_text user "{t}" (at {x:g} {y:g} {ang}) (layer "{layer}") {s._u()} '
                   f'(effects (font (size {sz} {sz}) (thickness {sz * .15:g}))))')

    def line(s, a, b, layer, w=.12):
        s.o.append(f'(fp_line (start {a[0]:g} {a[1]:g}) (end {b[0]:g} {b[1]:g}) (stroke (width {w}) (type solid)) '
                   f'(layer "{layer}") {s._u()})')

    def rect(s, x0, y0, x1, y1, layer, w=.12):
        s.o.append(f'(fp_rect (start {x0:g} {y0:g}) (end {x1:g} {y1:g}) (stroke (width {w}) (type solid)) (fill no) '
                   f'(layer "{layer}") {s._u()})')

    def tht(s, n, x, y, d, drill, shape="circle"):
        s.o.append(f'(pad "{n}" thru_hole {shape} (at {x:g} {y:g}) (size {d} {d}) (drill {drill}) '
                   f'(layers "*.Cu" "*.Mask") {s._u()})')

    def hole(s, x, y, d):
        s.o.append(f'(pad "" np_thru_hole circle (at {x:g} {y:g}) (size {d} {d}) (drill {d}) (layers "*.Cu" "*.Mask") {s._u()})')

    def smd(s, n, x, y, w, h, layers='"F.Cu" "F.Mask" "F.Paste"', extra=""):
        s.o.append(f'(pad "{n}" smd rect (at {x:g} {y:g}) (size {w} {h}) (layers {layers}) {extra} {s._u()})')

    def write(s, d):
        with open(os.path.join(d, s.name + ".kicad_mod"), "w") as f:
            f.write("\n".join(s.o) + "\n)\n")


def module(name, desc, pins, w, h, drill, d, labels, extra=None):
    """pins: {number: (x, y)} centred on the module; w x h is the outline."""
    f = FP(name, desc)
    f.text("Reference", "REF**", 0, -h / 2 - 1.4, "F.SilkS")
    f.text("Value", name, 0, h / 2 + 1.4, "F.Fab")
    f.rect(-w / 2, -h / 2, w / 2, h / 2, "F.SilkS")
    f.rect(-w / 2, -h / 2, w / 2, h / 2, "F.Fab", .1)
    f.rect(-w / 2 - .5, -h / 2 - .5, w / 2 + .5, h / 2 + .5, "F.CrtYd", .05)
    for n, (x, y) in pins.items():
        f.tht(n, x, y, d, drill, "rect" if n == 1 else "circle")
    for t, x, y, a in labels:
        f.label(t, x, y, ang=a, sz=.65 if t.isdigit() else .8)
    if extra:
        extra(f)
    return f


def footprints():
    out = []
    # TPS25982 VQFN-24, thermal pad split into IN (25) and GND (26)
    f = FP("Texas_RGE0024M_VQFN-24_4x4mm_P0.5mm_SplitEP",
           "TI RGE0024M, 4x4 mm VQFN-24 with SEPARATE thermal pads: 25 = IN, 26 = GND. Do not replace with a single-pad QFN-24", True)
    f.text("Reference", "REF**", 0, -3.3, "F.SilkS")
    f.text("Value", f.name, 0, 3.3, "F.Fab")
    for sx in (-1, 1):
        for sy in (-1, 1):
            if (sx, sy) != (-1, -1):
                f.line((sx * 2.11, sy * 2.11), (sx * 1.6, sy * 2.11), "F.SilkS")
                f.line((sx * 2.11, sy * 2.11), (sx * 2.11, sy * 1.6), "F.SilkS")
    f.label("o", -2.6, -2.2, sz=.6)
    f.rect(-2, -2, 2, 2, "F.Fab", .1)
    f.rect(-2.6, -2.6, 2.6, 2.6, "F.CrtYd", .05)
    for i in range(6):
        a = -1.25 + .5 * i
        f.smd(1 + i, -1.9125, a, .575, .24)
        f.smd(7 + i, a, 1.9125, .24, .575)
        f.smd(13 + i, 1.9125, -a, .575, .24)
        f.smd(19 + i, -a, -1.9125, .24, .575)
    f.smd(25, 0, -.625, 2.7, 1.45, '"F.Cu" "F.Mask"', "(zone_connect 2)")
    f.smd(26, 0, .925, 2.7, .85, '"F.Cu" "F.Mask"', "(zone_connect 2)")
    for x in (-.69, .69):  # about 75 % paste
        f.smd("", x, -.625, 1.15, 1.2, '"F.Paste"')
        f.smd("", x, .925, 1.15, .7, '"F.Paste"')
    for x in (-1.1, 0, 1.1):
        f.tht(25, x, -1.1, .5, .3)
        f.tht(25, x, -.15, .5, .3)
        f.tht(26, x, .925, .5, .3)
    f.o.append('(model "${KICAD9_3DMODEL_DIR}/Package_DFN_QFN.3dshapes/QFN-24-1EP_4x4mm_P0.5mm_EP2.7x2.7mm.step" '
               '(offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0)))')
    out.append(f)

    # Pololu D36V28Fx, seen from above with the pins along the bottom edge
    px = lambda x, up: (x - 8.89, 10.16 - up)
    pins = {1: px(6.35, 1.27), 2: px(8.89, 1.27), 3: px(11.43, 1.27), 4: px(13.97, 1.27), 5: px(16.51, 1.27), 6: px(6.35, 3.81)}
    lab = [("EN", pins[1][0] - 2, 8.9, 0), ("VIN", 0, 6.6, 90), ("GND", 3.8, 7.2, 0), ("5V", 7.6, 7.2, 0), ("PG", -4.6, 6.35, 0),
           ("D36V28F5", 0, 0, 0)]
    out.append(module("Pololu_D36V28Fx", "Pololu D36V28Fx step-down module, 17.8 x 20.3 mm", pins, 17.8, 20.3, 1.02, 1.8, lab,
                      lambda f: [f.hole(*px(2.2, 2.2), 2.2), f.hole(*px(15.7, 18.2), 2.2)]))

    # RP2350-Zero, seen from above with USB at the top
    pins = {}
    for i in range(9):
        pins[1 + i] = (-7.62, 1.59 + 2.54 * i - 11.75)
        pins[23 - i] = (7.62, 1.59 + 2.54 * i - 11.75)
    for i in range(5):
        pins[10 + i] = (-5.08 + 2.54 * i, 21.91 - 11.75)
    names = "5V GND 3V3 29 28 27 26 15 14 13 12 11 10 9 8 7 6 5 4 3 2 1 0".split()
    lab = [("USB", 0, -10.4, 0), ("RP2350-Zero", 0, -2, 0)]
    for n, (x, y) in pins.items():
        if 10 <= n <= 14:
            lab.append((names[n - 1], x, y - 1.6, 0))
        elif n in (9, 15):      # corner pins: keep clear of the bottom row
            lab.append((names[n - 1], x + (1.45 if x < 0 else -1.45), y - 1.35, 0))
        else:
            lab.append((names[n - 1], x + (2 if x < 0 else -2), y, 0))
    out.append(module("Waveshare_RP2350-Zero_THT", "Waveshare RP2350-Zero on pin headers, 18 x 23.5 mm", pins, 18, 23.5, 1.0, 1.7, lab))

    # XIAO, seen from above with USB at the top
    pins = {}
    for i in range(7):
        pins[1 + i] = (-7.62, -7.62 + 2.54 * i)
        pins[14 - i] = (7.62, -7.62 + 2.54 * i)
    names = "D0 D1 D2 D3 D4 D5 TX RX D8 D9 D10 3V3 GND 5V".split()
    lab = [("USB", 0, -9.4, 0), ("XIAO C3", 0, 0, 0)]
    for n, (x, y) in pins.items():
        lab.append((names[n - 1], x + (2.2 if x < 0 else -2.2), y, 0))
    out.append(module("Seeed_XIAO_THT", "Seeed Studio XIAO on pin headers, 17.8 x 21 mm", pins, 17.8, 21, .95, 1.6, lab))
    return out


def write():
    d = os.path.join(KI, LIB + ".pretty")
    os.makedirs(d, exist_ok=True)
    for f in footprints():
        f.write(d)
    with open(os.path.join(KI, LIB + ".kicad_sym"), "w") as f:
        f.write('(kicad_symbol_lib (version 20241209) (generator "gen_lib")\n' + "\n".join(symbol(n) for n in SYMS) + "\n)\n")
    for kind, ext in (("sym", ".kicad_sym"), ("fp", ".pretty")):
        with open(os.path.join(KI, f"{kind}-lib-table"), "w") as f:
            f.write(f'({kind}_lib_table\n  (version 7)\n  (lib (name "{LIB}")(type "KiCad")(uri "${{KIPRJMOD}}/{LIB}{ext}")'
                    f'(options "")(descr "Parts specific to the 0400Z_K80 carrier"))\n)\n')


if __name__ == "__main__":
    write()
