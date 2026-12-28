"""The duct on a stand-in K80, with the fan and power plug, to check the fit."""
import build123d as bd
from cad import model
import duct as D


def card_body():
    c = D.box(-267, 0, -15.0, 24.0, -5.0, 95.0)
    c -= D.prism_d(D.lip_poly(0.0), -240, 1)
    c -= D.box(-14, 1, -12.0, 5.2, 15.0, 39.0)
    fins = None
    for i in range(9):
        f = D.box(-238, -14, 1.9 + i * 2.1, 2.4 + i * 2.1, 0.5, 89.5)
        fins = f if fins is None else fins + f
    for v in D.EAR_HOLES:
        c -= bd.Pos(-4, -D.HOLE_U, -v) * bd.Rot(0, 90, 0) * bd.Cylinder(1.25, 10)
    return c, fins & D.prism_d(D.lip_poly(0.05), -240, 1)


def fan_body(raise_by=0.0):
    f = bd.Pos(D.DC, -D.UC, -D.FAN_V + raise_by) * (
        bd.extrude(bd.RectangleRounded(40, 40, 3), 28) - bd.Pos(0, 0, -1) * bd.extrude(bd.Circle(19), 30)
        + bd.Pos(0, 0, 1) * bd.extrude(bd.Circle(11), 26))
    for i in range(5):
        f += bd.Pos(D.DC, -D.UC, -D.FAN_V + raise_by + 10) * bd.Rot(0, 0, 72 * i) * bd.Pos(14.7, 0, 0) * bd.Rot(35, 0, 0) * bd.Box(9.4, 14, 1.2)
    for h in D.fan_holes(3.5, D.FAN_V - 40, D.FAN_V):
        f -= h
    return f


def plug_body():
    p = D.box(-12, 14, -11.5, 4.0, 17.5, 36.5)
    for i in range(4):
        for k in range(2):
            p += bd.Pos(40, 8.0 - 5.0 * k, -(20.5 + 4.3 * i)) * bd.Rot(0, 90, 0) * bd.Cylinder(1.4, 56)
    return p


def lab(s, n, c):
    s.label = n
    s.color = c
    return s


def parts():
    c, fins = card_body()
    return [lab(D.duct_half_a().shape, "half_a", "#3f9b4f"), lab(D.duct_half_b().shape, "half_b", "#8DC73F"),
            lab(D.guide_vane().shape, "guide_vane", "#f28500"), lab(c, "card", "#2b2d33"), lab(fins, "fins", "#9aa0a8"),
            lab(fan_body(), "fan", "#15171b"), lab(plug_body(), "plug", "#e8c21a")]


@model
def on_card():
    a = bd.Compound(children=parts())
    a.label = "on_card"
    return a


@model
def pieces():
    """The three printed pieces pulled apart along the thickness."""
    a = bd.Compound(children=[lab(D.duct_half_a().shape, "half_a", "#3f9b4f"),
                              lab(bd.Pos(0, -28, 0) * D.guide_vane().shape, "guide_vane", "#f28500"),
                              lab(bd.Pos(0, -62, 0) * D.duct_half_b().shape, "half_b", "#8DC73F")])
    a.label = "pieces"
    return a


PITCH, LID_V = 50.0, -44.0     # estimated from the Cubix manual and photos: lid about 39 mm above the cards


def adapter_body():
    """NVIDIA's two-plug power adapter: one card plug, 70 mm of wire, two 8-pin housings."""
    a = D.box(-12, 14, -11.5, 4.0, 17.5, 36.5)
    a += D.box(14, 84, -9.0, 2.0, 19.0, 35.0)
    a += D.box(84, 108, -14.0, -2.0, 4.0, 25.0) + D.box(84, 108, -14.0, -2.0, 29.0, 50.0)
    return a


@model
def in_cubix():
    """Two neighbouring cards at the Cubix spacing, with the lid."""
    kids = []
    for i in range(2):
        for q in parts()[:-1] + [lab(adapter_body(), "adapter", "#e8c21a")]:
            m = bd.Pos(0, -PITCH * i, 0) * q
            kids.append(lab(m, f"{q.label}_{i + 1}", q.color))
    kids.append(lab(D.box(-267, 110, -20, 85, LID_V - 1.2, LID_V), "lid", "#c9ced6"))
    a = bd.Compound(children=kids)
    a.label = "in_cubix"
    return a


if __name__ == "__main__":
    on_card(); pieces(); in_cubix()
