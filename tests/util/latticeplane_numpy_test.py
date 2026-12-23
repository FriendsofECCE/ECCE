#!/usr/bin/env python3
"""Triclinic lattice planes (#992): the C++ polygon area and d_hkl against
numpy. d from the metric tensor, area from a Monte-Carlo slab count (the
fraction of the cell in a thin slab of h f = m is area * thickness / V)."""
import subprocess, sys
try:
    import numpy as np
except ImportError:
    sys.exit(77)

exe = sys.argv[1]
cell = np.array([[5.1, 0.0, 0.0], [1.3, 4.4, 0.0], [-0.9, 1.1, 6.2]])
vol = abs(np.linalg.det(cell))
G = cell @ cell.T
rng = np.random.default_rng(1)
f = rng.random((3_000_000, 3))
fails = 0
for (h, k, l, m) in [(2, 0, 0, 1), (0, 0, 1, 0), (1, 1, 1, 1), (1, -1, 0, 0), (-1, 2, 1, 1),
                     (0, 1, 2, 1), (2, 1, -1, 0), (1, 1, 0, 1), (-2, -1, 3, 0)]:
    hv = np.array([h, k, l], float)
    d_np = 1.0 / np.sqrt(hv @ np.linalg.inv(G) @ hv)
    out = subprocess.run([exe] + [repr(float(x)) for x in cell.ravel()] +
                         [str(h), str(k), str(l), str(m)],
                         capture_output=True, text=True, check=True).stdout.split()
    area, d, n = float(out[0]), float(out[1]), int(out[2])
    ok = abs(d - d_np) < 1e-9 * d_np
    delta = 0.02
    frac = np.mean(np.abs(f @ hv - m) < delta / 2)
    area_np = frac * vol * np.sqrt(hv @ np.linalg.inv(G) @ hv) / delta
    # a plane that only touches the cell has no area and no slab content
    if (h, k, l, m) == (0, 0, 1, 0):  # a face: the slab would be half empty
        area_np = np.linalg.norm(np.cross(cell[0], cell[1]))
        ok2 = abs(area - area_np) < 1e-9 * area_np
    else:
        ok2 = (area == 0 and area_np < 0.5) or abs(area - area_np) < 0.03 * max(area, 1)
    print("ok  " if ok and ok2 else "FAIL", (h, k, l, m), "d", round(d, 6), round(d_np, 6),
          "area", round(area, 4), round(area_np, 4), "corners", n)
    fails += not (ok and ok2)
sys.exit(1 if fails else 0)
