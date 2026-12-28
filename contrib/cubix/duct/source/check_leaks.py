"""Flood the outside with air on a 0.4 mm grid and see whether it reaches the inside.
The card face (d = 0) and the fan seat are treated as sealed. Usage: check_leaks.py half_a.stl half_b.stl"""
import sys, numpy as np, trimesh
from PIL import Image, ImageDraw
from scipy import ndimage
H = 0.4
ms = [trimesh.load(p) for p in sys.argv[1:]]
x0, x1, y0, y1, z0, z1 = 0.0, 56.0, -42.0, 20.0, -98.0, 3.0
nx, ny = int((x1-x0)/H), int((y1-y0)/H)
zs = np.arange(z0, z1, H) + 0.013
solid = np.zeros((len(zs), ny, nx), bool)
for m in ms:
    for k, z in enumerate(zs):
        s = m.section([0, 0, 1], [0, 0, z])
        if s is None: continue
        acc = np.zeros((ny, nx), bool)
        for loop in s.discrete:
            im = Image.new("1", (nx, ny)); ImageDraw.Draw(im).polygon([((p[0]-x0)/H - .5, (p[1]-y0)/H - .5) for p in loop], fill=1)
            acc ^= np.array(im)
        solid[k] |= acc
fan = np.ix_(zs > -5.0, (np.arange(ny)*H + y0 > -37.0) & (np.arange(ny)*H + y0 < 3.0), np.arange(nx)*H > 4.5)
solid[fan] = True                      # the fan covers its seat
lab, n = ndimage.label(~solid)
at = lambda d, u, v: lab[int((-v-z0)/H), int((-u-y0)/H), int((d-x0)/H)]
inside, outside = at(20, 15, 20), at(54, -10, 60)
print("inside label", inside, "outside label", outside, "->", "LEAK" if inside == outside else "sealed at 0.4 mm")
