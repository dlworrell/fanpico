"""Slide the pieces together along the thickness and report what touches on the way."""
import build123d as bd
import duct as D
a, b, v = D.duct_half_a().shape, D.duct_half_b().shape, D.guide_vane().shape
def vol(x, y):
    r = x & y
    try: return sum(s.volume for s in r.solids())
    except Exception: return 0.0
print("planted fault (vane pushed 1 mm into A):", round(vol(a, bd.Pos(0, 1, 0) * v), 2))
for s in (0, 0.5, 1.5, 3, 5, 8, 12, 20):
    bb = bd.Pos(0, -s, 0) * b
    av = vol(a, bb); r = (a & bb).solids() if av > 1e-6 else []
    print(s, "A-B", round(av, 3), [tuple(round(c, 1) for c in q.center()) for q in r], "vane-A", round(vol(a, bd.Pos(0, -s, 0) * v), 3), "vane-B", round(vol(v, bb), 3))
