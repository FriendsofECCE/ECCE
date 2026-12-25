#!/usr/bin/env python3
"""ecce-xrd: calculated X-ray diffraction patterns (#971).

    ecce-xrd fibre STRUCTURE [options]     fibre pattern: molecules aligned on
                                           one axis, randomly rotated about it
    ecce-xrd debye STRUCTURE [options]     Debye scattering of molecule/cell contents
    ecce-xrd powder STRUCTURE [options]    powder pattern of a periodic structure
    ecce-xrd reflection STRUCTURE H K L    one reflection worked out step by step
    ecce-xrd layer STRUCTURE --zone l=0    reciprocal-lattice layer (hk0, h0l, 0kl) of a
                                           periodic structure, spots sized by |F|^2 (#972)

The structure is an .xyz, .pdb or .mvm file; --select takes atom numbers from
1 ("1-40,57").  Powder takes a .cif, an .mvm with lattice_vectors or an .xyz
whose comment line has Lattice="ax ay az bx by bz cx cy cz" (extended xyz, as the
Builder writes it).  The script needs Python's standard library only; the sums over
atoms and pixels are done by ecce-numerics (src/util/numerics/Diffraction.C).

Units: reciprocal space is S = 1/d in 1/Angstrom, with R the component
perpendicular to the fibre axis and Z the component along it.  A flat film
perpendicular to the beam, the fibre axis in the film plane perpendicular to
the beam (optionally tilted), maps a film point to (R, Z) through the Ewald
sphere; no iteration is needed.
"""
import argparse
import array
import csv
from fractions import Fraction
import itertools
import json
import math
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import time
import zlib

# International Tables for Crystallography Vol. C, Table 6.1.1.4 (Cromer-Mann,
# the "IT92" set): f(s) = sum a_i exp(-b_i s^2) + c, s = sin(theta)/lambda.
_FF = {
    "H": ((0.493002, 0.322912, 0.140191, 0.040810),
          (10.5109, 26.1257, 3.14236, 57.7997), 0.003038),
    "C": ((2.31000, 1.02000, 1.58860, 0.865000),
          (20.8439, 10.2075, 0.568700, 51.6512), 0.215600),
    "N": ((12.2126, 3.13220, 2.01250, 1.16630),
          (0.005700, 9.89330, 28.9975, 0.582600), -11.529),
    "O": ((3.04850, 2.28680, 1.54630, 0.867000),
          (13.2771, 5.70110, 0.323900, 32.9089), 0.250800),
    "Na": ((4.76260, 3.17360, 1.26740, 1.11280),
           (3.28500, 8.84220, 0.313600, 129.424), 0.676000),
    "Mg": ((5.42040, 2.17350, 1.22690, 2.30730),
           (2.82750, 79.2611, 0.380800, 7.19370), 0.858400),
    "P": ((6.43450, 4.17910, 1.78000, 1.49080),
          (1.90670, 27.1570, 0.526000, 68.1645), 1.11490),
    "S": ((6.90530, 5.20340, 1.43790, 1.58630),
          (1.46790, 22.2151, 0.253600, 56.1720), 0.866900),
    "Cl": ((11.4604, 7.19640, 6.25560, 1.64550),
           (0.010400, 1.16620, 18.5194, 47.7784), -9.5574),
    "K": ((8.21860, 7.43980, 1.05190, 0.865900),
          (12.7949, 0.774800, 213.187, 41.6841), 1.42280),
    "Ca": ((8.62660, 7.38730, 1.58990, 1.02110),
           (10.4421, 0.659900, 85.7484, 178.437), 1.37510),
    "Fe": ((11.7695, 7.35730, 3.52220, 2.30450),
           (4.76110, 0.307200, 15.3535, 76.8805), 1.03690),
    "Zn": ((14.0743, 7.03180, 5.16520, 2.41000),
           (3.26550, 0.233300, 10.3163, 58.7097), 1.30410),
    "Li": ((1.1282, 0.7508, 0.6175, 0.4653),
          (3.9546, 1.0524, 85.3905, 168.261), 0.0377),
    "Be": ((1.5919, 1.1278, 0.5391, 0.7029),
          (43.6427, 1.8623, 103.483, 0.542), 0.0385),
    "B": ((2.0545, 1.3326, 1.0979, 0.7068),
          (23.2185, 1.021, 60.3498, 0.1403), -0.1932),
    "F": ((3.5392, 2.6412, 1.517, 1.0243),
          (10.2825, 4.2944, 0.2615, 26.1476), 0.2776),
    "Ne": ((3.9553, 3.1125, 1.4546, 1.1251),
          (8.4042, 3.4262, 0.2306, 21.7184), 0.3515),
    "Al": ((6.4202, 1.9002, 1.5936, 1.9646),
          (3.0387, 0.7426, 31.5472, 85.0886), 1.1151),
    "Si": ((6.2915, 3.0353, 1.9891, 1.541),
          (2.4386, 32.3337, 0.6785, 81.6937), 1.1407),
    "Ti": ((9.7595, 7.3558, 1.6991, 1.9021),
          (7.8508, 0.5, 35.6338, 116.105), 1.2807),
    "V": ((10.2971, 7.3511, 2.0703, 2.0571),
          (6.8657, 0.4385, 26.8938, 102.478), 1.2199),
    "Cr": ((10.6406, 7.3537, 3.324, 1.4922),
          (6.1038, 0.392, 20.2626, 98.7399), 1.1832),
    "Mn": ((11.2819, 7.3573, 3.0193, 2.2441),
          (5.3409, 0.3432, 17.8674, 83.7543), 1.0896),
    "Co": ((12.2841, 7.3409, 4.0034, 2.3488),
          (4.2791, 0.2784, 13.5359, 71.1692), 1.0118),
    "Ni": ((12.8376, 7.292, 4.4438, 2.38),
          (3.8785, 0.2565, 12.1763, 66.3421), 1.0341),
    "Cu": ((13.338, 7.1676, 5.6158, 1.6735),
          (3.5828, 0.247, 11.3966, 64.8126), 1.191),
    "Br": ((17.1789, 5.2358, 5.6377, 3.9851),
          (2.1723, 16.5796, 0.2609, 41.4328), 2.9557),
    "Rb": ((17.1784, 9.6435, 5.1399, 1.5292),
          (1.7888, 17.3151, 0.2748, 164.934), 3.4873),
    "Sr": ((17.5663, 9.8184, 5.422, 2.6694),
          (1.5564, 14.0988, 0.1664, 132.376), 2.5064),
    "Mo": ((3.7025, 17.2356, 12.8876, 3.7429),
          (0.2772, 1.0958, 11.004, 61.6584), 4.3875),
    "Ag": ((19.2808, 16.6885, 4.8045, 1.0463),
          (0.6446, 7.4726, 24.6605, 99.8156), 5.179),
    "Cs": ((20.3892, 19.1062, 10.662, 1.4953),
          (3.569, 0.3107, 24.3879, 213.904), 3.3352),
    "Ba": ((20.3361, 19.297, 10.888, 2.6959),
          (3.216, 0.2756, 20.2073, 167.202), 2.7731),
    "Au": ((16.8819, 18.5913, 25.5582, 5.86),
          (0.4611, 8.6216, 1.4826, 36.3956), 12.0658),
    "Pt": ((27.0059, 17.7639, 15.7131, 5.7837),
          (1.51293, 8.81174, 0.424593, 38.6103), 11.6883),
    "Pb": ((31.0617, 13.0637, 18.442, 5.9696),
          (0.6902, 2.3576, 8.618, 47.2579), 13.4118),
    "Po": ((34.6726, 15.4733, 13.1138, 7.02588),
          (0.700999, 3.55078, 9.55642, 47.0045), 13.677),
    # Ions: the same table as above, as held by gemmi 0.6 (MPL-2.0 or LGPL-3).
    "Li+": ((0.6968, 0.7888, 0.3414, 0.1563),
           (4.6237, 1.9557, 0.6316, 10.0953), 0.0167),
    "Na+": ((3.2565, 3.9362, 1.3998, 1.0032),
           (2.6671, 6.1153, 0.2001, 14.039), 0.404),
    "K+": ((7.9578, 7.4917, 6.359, 1.1915),
          (12.6331, 0.7674, -0.002, 31.9128), -4.9978),
    "Mg2+": ((3.4988, 3.8378, 1.3284, 0.8497),
            (2.1676, 4.7542, 0.185, 10.1411), 0.4853),
    "Ca2+": ((15.6348, 7.9518, 8.4372, 0.8537),
            (-0.0074, 0.6089, 10.3116, 25.9905), -14.875),
    "O2-": ((3.7504, 2.84294, 1.54298, 1.62091),
           (16.5151, 6.59203, 0.319201, 43.3486), 0.24206),
    "F-": ((3.6322, 3.51057, 1.26064, 0.940706),
          (5.27756, 14.7353, 0.442258, 47.3437), 0.653396),
    "Cl-": ((18.2915, 7.2084, 6.5337, 2.3386),
           (0.0066, 1.1717, 19.5424, 60.4486), -16.378),
    "Br-": ((17.1718, 6.3338, 5.5754, 3.7272),
           (2.2059, 19.3345, 0.2871, 58.1535), 3.1776),
}


def _dot(u, v):
    return sum(a * b for a, b in zip(u, v))


def _norm(v):
    return math.sqrt(_dot(v, v))


def _unit(v):
    n = _norm(v)
    return [x / n for x in v]


def _cross(u, v):
    return [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]


def _apply(m, v):
    """Matrix times column."""
    return [_dot(row, v) for row in m]


def _row_times(v, m):
    """Row times matrix: a fractional position to Cartesian, hkl to the reciprocal vector."""
    return [_dot(v, col) for col in zip(*m)]


def _times(a, b):
    return [_row_times(row, b) for row in a]


def _transposed(m):
    return [list(c) for c in zip(*m)]


def _identity():
    return [[1, 0, 0], [0, 1, 0], [0, 0, 1]]


def _det(m):
    return _dot(m[0], _cross(m[1], m[2]))


def reciprocal(lat):
    """Rows a*, b*, c* with a_i . b_j = delta_ij: the inverse, transposed."""
    v = _det(lat)
    if v == 0:
        raise ValueError("the cell has no volume")
    return [[x / v for x in _cross(lat[(i + 1) % 3], lat[(i + 2) % 3])] for i in range(3)]


def _eigen(m):
    """(eigenvalues, eigenvectors as rows) of a small symmetric matrix, by
    Jacobi rotations."""
    a = [list(map(float, row)) for row in m]
    n = len(a)
    vec = [[float(i == j) for j in range(n)] for i in range(n)]
    for _ in range(60):
        off = sum(a[i][j] ** 2 for i in range(n) for j in range(i))
        if off <= 1e-34 * sum(a[i][i] ** 2 for i in range(n)):
            break
        for p in range(n):
            for q in range(p + 1, n):
                if a[p][q] == 0:
                    continue
                th = (a[q][q] - a[p][p]) / (2 * a[p][q])
                t = math.copysign(1, th) / (abs(th) + math.hypot(th, 1))
                c = 1 / math.hypot(t, 1)
                s = t * c
                for row in a:
                    row[p], row[q] = c * row[p] - s * row[q], s * row[p] + c * row[q]
                a[p], a[q] = ([c * x - s * y for x, y in zip(a[p], a[q])],
                              [s * x + c * y for x, y in zip(a[p], a[q])])
                vec[p], vec[q] = ([c * x - s * y for x, y in zip(vec[p], vec[q])],
                                  [s * x + c * y for x, y in zip(vec[p], vec[q])])
    return [a[i][i] for i in range(n)], vec


def _solve3(m, v):
    """x of m x = v (Cramer)."""
    c = _transposed(m)
    d = _det(m)
    return [_det([v if j == i else c[j] for j in range(3)]) / d for i in range(3)]


def arange(start, stop, step):
    return [start + i * ((start + step) - start) for i in range(max(0, math.ceil((stop - start) / step)))]


def percentile(values, percent):
    v = sorted(values)
    at = percent / 100.0 * (len(v) - 1)
    lo = int(at)
    return v[lo] + (v[min(lo + 1, len(v) - 1)] - v[lo]) * (at - lo)


def find_numerics():
    """ECCE's program for the numbers, beside this script in an installed ECCE."""
    given = os.environ.get("ECCE_NUMERICS")
    if given:
        if shutil.which(given):
            return shutil.which(given)
        raise ValueError("ecce-numerics not found at %s (ECCE_NUMERICS)" % given)
    exe = "ecce-numerics.exe" if os.name == "nt" else "ecce-numerics"
    dirs = [os.path.dirname(os.path.abspath(__file__))]
    if os.environ.get("ECCE_HOME"):
        dirs.insert(0, os.path.join(os.environ["ECCE_HOME"], "bin"))
    for d in dirs:
        if os.access(os.path.join(d, exe), os.X_OK):
            return os.path.join(d, exe)
    p = shutil.which("ecce-numerics")
    if p:
        return p
    raise ValueError("ECCE's ecce-numerics program is not installed; set ECCE_NUMERICS to its path")


def numerics(what, **blocks):
    """{name: array} from `ecce-numerics xrd-WHAT`; blocks are numbers or lists of them."""
    ask = []
    for name, v in blocks.items():
        data = array.array("d", v if hasattr(v, "__len__") else [v])
        ask += [b"%s %d\n" % (name.encode(), len(data)), data.tobytes()]
    p = subprocess.run([find_numerics(), "xrd-" + what], input=b"".join(ask), stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    if p.returncode:
        said = p.stderr.decode("utf-8", "replace").strip().splitlines()
        raise ValueError(said[-1] if said else "ecce-numerics stopped with code %d" % p.returncode)
    out, at = {}, 0
    while at < len(p.stdout):
        end = p.stdout.index(b"\n", at)
        name, kind, count = p.stdout[at:end].decode("ascii").split()
        data = array.array(kind)
        at = end + 1 + int(count) * data.itemsize
        data.frombytes(p.stdout[end + 1:at])
        out[name] = data
    return out


def _flat(rows):
    return [x for row in rows for x in row]


def _triples(v):
    """Whole numbers, three to a row."""
    v = [int(x) for x in v]
    return list(zip(v[::3], v[1::3], v[2::3]))


def _kinds(symbols):
    """The blocks "kind" and "factors" that tell the program each atom's f."""
    elements = sorted(set(symbols))
    for e in elements:
        form_factor(e, 0.0)
    index = {e: i for i, e in enumerate(elements)}
    return {"kind": [index[s] for s in symbols],
            "factors": [x for e in elements for x in _FF[e][0] + _FF[e][1] + (_FF[e][2],)]}


def _crystal(lat, sym, frac, occ):
    return dict(_kinds(sym), lattice=_flat(lat), frac=_flat(frac), occ=occ)


def form_factor(symbol, s):
    """Atomic form factor at s = sin(theta)/lambda = 1/(2d)."""
    try:
        a, b, c = _FF[symbol]
    except KeyError:
        raise ValueError("no form factor for element %r (have %s)"
                         % (symbol, " ".join(sorted(_FF))))
    return sum(ai * math.exp(-bi * s * s) for ai, bi in zip(a, b)) + c


# ----------------------------------------------------------------- structure

def _norm_symbol(text):
    t = "".join(ch for ch in text if ch.isalpha())
    if not t:
        raise ValueError("no element in %r" % text)
    t = t[0].upper() + t[1:2].lower()
    return t if t in _FF else t[0]


def ion_key(el, q):
    """Table key of element el with formal charge q ("Cl-", "Mg2+"); the neutral
    element when the table has no such ion."""
    key = el + (str(abs(q)) if abs(q) > 1 else "") + ("+" if q > 0 else "-")
    return key if q and key in _FF else el


def _label_charge(text):
    """Formal charge written in a type symbol or label: Na1+, O2-, Cl-, Fe+3."""
    m = re.match(r"^[A-Za-z]{1,2}(?:(\d)([+-])|([+-])(\d?))$", text.strip())
    if not m:
        return 0
    if m.group(1):
        return int(m.group(1)) * (1 if m.group(2) == "+" else -1)
    return (int(m.group(4) or 1)) * (1 if m.group(3) == "+" else -1)


def parse_ions(text):
    """--ions: "none" (neutral atoms), "auto" (charges written in the file) or
    typed charges "K=1,Cl=-1" -> (mode, {element: charge})."""
    text = (text or "none").strip()
    if text.lower() in ("none", "auto"):
        return text.lower(), {}
    typed = {}
    for part in text.split(","):
        el, _, q = part.partition("=")
        try:
            typed[_norm_symbol(el.strip())] = int(q)
        except ValueError:
            raise ValueError("--ions: write none, auto or element=charge pairs such as K=1,Cl=-1 (got %r)" % part)
    return "typed", typed


def read_structure(path):
    """(symbols, coordinates[n, 3] in Angstrom) of an .xyz, .pdb or .mvm."""
    ext = os.path.splitext(path)[1].lower()
    sym, xyz = [], []
    with open(path) as f:
        lines = f.read().splitlines()
    if ext == ".pdb":
        for ln in lines:
            if ln.startswith(("ATOM", "HETATM")):
                el = ln[76:78].strip() or ln[12:16].strip()
                sym.append(_norm_symbol(el))
                xyz.append([float(ln[30:38]), float(ln[38:46]), float(ln[46:54])])
    elif ext == ".mvm":
        on = False
        for ln in lines:
            w = ln.split()
            if ln.startswith("atom_list:"):
                on = True
            elif on and len(w) >= 4:
                sym.append(_norm_symbol(w[0]))
                xyz.append([float(v) for v in w[1:4]])
            elif on:
                break
    else:
        n = int(lines[0].split()[0])
        for ln in lines[2:2 + n]:
            w = ln.split()
            sym.append(_norm_symbol(w[0]))
            xyz.append([float(v) for v in w[1:4]])
    if not sym:
        raise ValueError("no atoms read from %s" % path)
    return sym, xyz


def parse_selection(text, natoms):
    """'1-40,57' -> zero-based indices; empty text selects everything."""
    if not text:
        return list(range(natoms))
    idx = []
    for part in text.replace(" ", "").split(","):
        if not part:
            continue
        a, _, b = part.partition("-")
        lo, hi = int(a), int(b or a)
        if lo < 1 or hi > natoms or hi < lo:
            raise ValueError("selection %r is outside 1-%d" % (part, natoms))
        idx.extend(range(lo - 1, hi))
    return sorted(set(idx))


def _centred(xyz):
    """(centre, positions from the centre)."""
    c = [sum(x) / len(xyz) for x in zip(*xyz)]
    return c, [[x - m for x, m in zip(p, c)] for p in xyz]


def fibre_axis(xyz):
    """Principal axis of the atoms with the largest spread (the helix axis).

    Both directions describe the same axis and give the same pattern.  Printed is
    the one with y negative; without a y component, the largest component is
    positive."""
    cols = list(zip(*_centred(xyz)[1]))
    w, v = _eigen([[_dot(a, b) for b in cols] for a in cols])
    axis = v[w.index(max(w))]
    turn = axis[1] > 0 if abs(axis[1]) > 1e-6 else max(axis, key=abs) < 0
    return [-x for x in axis] if turn else axis


def _across(axis):
    """Two unit vectors perpendicular to a unit vector."""
    e1 = _unit(_cross(axis, [1.0, 0, 0] if abs(axis[0]) < 0.9 else [0, 1.0, 0]))
    return e1, _cross(axis, e1)


class Model:
    """Atoms in cylindrical coordinates about the fibre axis."""

    def __init__(self, symbols, xyz, axis=None, centred=True):
        self.explicit_axis = axis is not None
        self.xyz = [[float(v) for v in p] for p in xyz]
        self.axis = _unit(fibre_axis(self.xyz) if axis is None else [float(v) for v in axis])
        e1, e2 = _across(self.axis)
        c = _centred(self.xyz)[1] if centred else self.xyz
        self.z = [_dot(p, self.axis) for p in c]
        xy = [(_dot(p, e1), _dot(p, e2)) for p in c]
        self.r = [math.hypot(x, y) for x, y in xy]
        self.phi = [math.atan2(y, x) for x, y in xy]
        self.symbols = list(symbols)
        self.kinds = _kinds(self.symbols)

    def blocks(self):
        return dict(self.kinds, r=self.r, phi=self.phi, z=self.z)


# ------------------------------------------------------------- calculation

def intensity_rz(model, rs, zs, bfactor=0.0):
    """Cylindrically averaged |F|^2 on the grid rs x zs (1/Angstrom), a row for
    each R:  I = sum_n |sum_j f_j J_n(2 pi R r_j) e^{-i n phi_j}
    e^{2 pi i Z z_j}|^2.  The form factor depends on |S| = sqrt(R^2 + Z^2)."""
    i = numerics("cylinder", R=rs, Z=zs, B=bfactor, **model.blocks())["I"]
    return [i[k:k + len(zs)] for k in range(0, len(i), len(zs))]


def helical_repeat(model):
    """Fit a screw to consecutive P or peptide N anchors in file order.

    Reject short, bent or irregular chains rather than inventing a repeat.
    The rational approximation closes the measured screw into an axial cell.
    """
    for element, cutoff in (("P", 9.0), ("N", 4.0)):
        anchors = [p for p, s in zip(model.xyz, model.symbols) if s == element]
        if len(anchors) < 6:
            continue
        chains = [[anchors[0]]]
        for p in anchors[1:]:
            if math.dist(p, chains[-1][-1]) > cutoff:
                chains.append([])
            chains[-1].append(p)
        chain = max(chains, key=len)
        if len(chain) < 6:
            continue
        ac, a = _centred(chain[:-1])
        bc, b = _centred(chain[1:])
        # the rotation of a onto b as a quaternion (Horn, J. Opt. Soc. Am. A 4, 629, 1987)
        s = [[sum(p[i] * q[j] for p, q in zip(a, b)) for j in range(3)] for i in range(3)]
        u = [s[1][2] - s[2][1], s[2][0] - s[0][2], s[0][1] - s[1][0]]
        trace = s[0][0] + s[1][1] + s[2][2]
        w, v = _eigen([[trace] + u] + [[u[i]] + [s[i][j] + s[j][i] - (trace if i == j else 0) for j in range(3)]
                                       for i in range(3)])
        quat = v[w.index(max(w))]
        if _norm(quat[1:]) < 1e-9:
            continue            # no rotation, so no screw
        rot = _quaternion_matrix(quat)
        shift = [x - y for x, y in zip(bc, _apply(rot, ac))]
        error = math.sqrt(sum(math.dist(_apply(rot, p), q) ** 2 for p, q in zip(a, b)) / len(a))
        if error > 0.15:
            continue
        axis = _unit(quat[1:])
        rise = _dot(shift, axis)
        if rise < 0:
            axis, rise = [-x for x in axis], -rise
        if model.explicit_axis and abs(_dot(axis, model.axis)) < 0.999:
            continue
        angle = math.atan2(_dot(axis, [rot[2][1] - rot[1][2], rot[0][2] - rot[2][0], rot[1][0] - rot[0][1]]) / 2,
                           (rot[0][0] + rot[1][1] + rot[2][2] - 1) / 2)
        turns = Fraction(angle / (2 * math.pi)).limit_denominator(20)
        if (rise < 0.5 or abs(angle) < 0.2 or turns.numerator == 0 or
                abs(float(turns) * 2 * math.pi - angle) > math.radians(1)):
            continue
        origin = _solve3([[float(i == j) - rot[i][j] + axis[i] * axis[j] for j in range(3)] for i in range(3)],
                         [x - rise * y for x, y in zip(shift, axis)])
        # Keep complete interior steps, then fold them onto one screw unit.
        # Averaging equivalent units removes end caps and small model deviations.
        xyz = [[x - y for x, y in zip(p, origin)] for p in model.xyz]
        z = [_dot(p, axis) for p in xyz]
        lo = math.ceil(min(z) / rise) + 1
        hi = math.floor(max(z) / rise) - 1
        if hi - lo < 3:
            continue
        kept, folded = [], []
        for sym, p, h in zip(model.symbols, xyz, z):
            if not lo * rise <= h < hi * rise:
                continue
            k = math.floor(h / rise)
            theta = -k * float(turns) * 2 * math.pi
            radial = [x - h * y for x, y in zip(p, axis)]
            kept.append(sym)
            folded.append([x * math.cos(theta) + c * math.sin(theta) + (h - k * rise) * y
                           for x, c, y in zip(radial, _cross(axis, radial), axis)])
        # a helix keeps its screw axis: the atoms are not centred
        return {"motif": Model(kept, folded, axis, centred=False), "rise": rise, "units": turns.denominator,
                "turns": turns.numerator, "repeat": rise * turns.denominator,
                "weight": turns.denominator / (hi - lo), "fit_rmsd": error,
                "anchor": element, "axis": axis}
    raise ValueError("no regular helical backbone found; use --transform finite for non-helical fibres")


def _helix_block(helix):
    return [helix[k] for k in ("repeat", "units", "turns", "weight")]


def helical_lines(helix, rs, layers, bfactor=0.0):
    """Line weights, a row for each R: sum over n with l - n*t divisible by u, Z = l/c."""
    i = numerics("lines", R=rs, layers=layers, B=bfactor, helix=_helix_block(helix), **helix["motif"].blocks())["I"]
    return [i[k:k + len(layers)] for k in range(0, len(i), len(layers))]


def scale_display(i, smin, beamstop, mode, decades, gamma):
    """Intensities to 0..1 for display; smin is |S|^2.  The centre (|S| <
    beamstop) is masked first: it holds the (sum of f)^2 peak and would set the scale."""
    keep = [s >= 0 and math.sqrt(s) >= beamstop for s in smin]
    kept = [v for v, k in zip(i, keep) if k]
    ref = max(percentile(kept, 99.9) if kept else max(i), 1e-300)
    if mode == "log":
        def shade(v):
            return 1 + math.log10(max(v / ref, 1e-300)) / decades
    elif mode == "sqrt":
        def shade(v):
            return math.sqrt(max(v / ref, 0.0))
    else:
        def shade(v):
            return v / ref
    none = min(1.0, max(0.0, shade(0.0))) ** gamma
    return [min(1.0, max(0.0, shade(v))) ** gamma if k else none for v, k in zip(i, keep)]


def write_png(path, gray, width):
    """8-bit greyscale PNG of numbers in 0..1, row by row."""
    img = Picture(width, len(gray) // width, 1)
    img.data[:] = bytes([round(255 * min(1.0, max(0.0, v))) for v in gray])
    img.write(path)


# --------------------------------------------------------------------- fibre

def write_npy(path, values, width):
    """A table of doubles in numpy's file format, version 1.0."""
    head = "{'descr': '<f8', 'fortran_order': False, 'shape': (%d, %d), }" % (len(values) // width, width)
    head += " " * (63 - (10 + len(head)) % 64) + "\n"
    data = array.array("d", values)
    if sys.byteorder == "big":
        data.byteswap()
    with open(path, "wb") as f:
        f.write(b"\x93NUMPY\x01\x00" + struct.pack("<H", len(head)) + head.encode("ascii") + data.tobytes())


def fibre_pattern(model, wavelength=1.5418, distance=30.0, film=40.0, pixels=400,
                  bfactor=20.0, length=100.0, misalignment=8.0, tilt=0.0,
                  map_kind="film", rmax=None, zmax=None, step=0.005, transform="auto"):
    """The pattern as a dict: x, y (the image's axes, mm or 1/Angstrom, top row
    first), and R, Z, I of every pixel, row after row."""
    n = pixels
    if map_kind == "film":
        x = [(i + 0.5) / n * film - film / 2 for i in range(n)]
        y = [film / 2 - (i + 0.5) / n * film for i in range(n)]
        where = {"film": [wavelength, distance, film, tilt]}
    else:
        rg, zg = rmax or 0.5, zmax or 0.5
        x = [-rg + i * (2 * rg / max(n - 1, 1)) for i in range(n)]
        y = [zg - i * (2 * zg / max(n - 1, 1)) for i in range(n)]
        where = {"plane": [rg, zg]}
    helix = None
    if transform != "finite":
        try:
            helix = helical_repeat(model)
        except ValueError:
            if transform == "helical":
                raise
    if helix:
        where["helix"] = _helix_block(helix)
    p = numerics("fibre", pixels=n, B=bfactor, length=length, misalignment=misalignment, step=step,
                 **where, **(helix["motif"] if helix else model).blocks())
    return {"x": x, "y": y, "R": p["R"], "Z": p["Z"], "I": p["I"], "helix": helix}


# -------------------------------------------------------------------- powder

CU_KA1 = 1.5406

# Reflections of one d are merged into one line (their intensities added), so
# the multiplicity is counted and no space-group tables are needed.
_NUM = re.compile(r"([+-]?)(?:(\d+\.?\d*|\.\d+)(?:/(\d+))?\*?)?([xyz])?")


def parse_symop(text):
    """'-y,x-y,z+1/3' -> (rotation[3][3], translation[3])."""
    parts = text.lower().replace(" ", "").split(",")
    if len(parts) != 3:
        raise ValueError("bad symmetry operation %r" % text)
    rot, tr = [[0.0] * 3 for _ in range(3)], [0.0] * 3
    for i, part in enumerate(parts):
        for m in _NUM.finditer(part):
            sign, num, den, var = m.groups()
            if not num and not var:
                continue
            v = float(num) if num else 1.0
            if den:
                v /= float(den)
            v = -v if sign == "-" else v
            if var:
                rot[i]["xyz".index(var)] += v
            else:
                tr[i] += v
    return rot, tr


def cell_vectors(a, b, c, alpha, beta, gamma):
    """Rows a, b, c with a along x and b in the xy plane (the PDB frame)."""
    al, be, ga = (math.radians(v) for v in (alpha, beta, gamma))
    cx = c * math.cos(be)
    cy = c * (math.cos(al) - math.cos(be) * math.cos(ga)) / math.sin(ga)
    return [[a, 0.0, 0.0], [b * math.cos(ga), b * math.sin(ga), 0.0],
            [cx, cy, math.sqrt(max(c * c - cx * cx - cy * cy, 0.0))]]


def _cif_blocks(text):
    """Items and loops of the first data block: ({tag: value}, [(tags, rows)])."""
    items, loops = {}, []
    toks = []
    for ln in text.splitlines():
        if ln.lstrip().startswith("#"):
            continue
        for t in re.findall(r"'[^']*'|\"[^\"]*\"|\S+", ln):
            toks.append(t[1:-1] if t[0] in "'\"" and len(t) > 1 else t)
    i, seen = 0, False
    while i < len(toks):
        t = toks[i]
        if t.startswith("data_"):
            if seen:
                break
            seen = True
            i += 1
        elif t == "loop_":
            i += 1
            tags = []
            while i < len(toks) and toks[i].startswith("_"):
                tags.append(toks[i].lower())
                i += 1
            vals = []
            while i < len(toks) and not toks[i].startswith("_") and \
                    toks[i] != "loop_" and not toks[i].startswith("data_"):
                vals.append(toks[i])
                i += 1
            n = len(tags)
            loops.append((tags, [vals[k:k + n] for k in range(0, len(vals) - n + 1, n)]))
        elif t.startswith("_") and i + 1 < len(toks):
            items[t.lower()] = toks[i + 1]
            i += 2
        else:
            i += 1
    return items, loops


def _cif_float(v):
    return float(re.sub(r"\(.*?\)", "", v)) if v not in (".", "?") else 0.0


def read_cif(path, ions="none"):
    """(lattice, symbols, fractional[n, 3], occupancy[n]) with the symmetry
    operations of the file applied (P1 when it lists none)."""
    with open(path) as f:
        items, loops = _cif_blocks(f.read())
    try:
        lat = cell_vectors(*(_cif_float(items["_cell_" + k]) for k in
                             ("length_a", "length_b", "length_c",
                              "angle_alpha", "angle_beta", "angle_gamma")))
    except KeyError:
        raise ValueError("%s has no cell (_cell_length_a ...)" % path)
    ops, atoms = [], None
    for tags, rows in loops:
        for key in ("_symmetry_equiv_pos_as_xyz", "_space_group_symop_operation_xyz"):
            if key in tags:
                ops = [parse_symop(r[tags.index(key)]) for r in rows]
        if "_atom_site_fract_x" in tags:
            atoms = (tags, rows)
    if atoms is None:
        raise ValueError("%s has no atom_site_fract_x loop" % path)
    if not ops:
        ops = [(_identity(), [0.0] * 3)]
    tags, rows = atoms
    col = {t: tags.index(t) for t in tags}
    mode, typed = parse_ions(ions)
    sym, frac, occ = [], [], []
    for r in rows:
        raw = (r[col["_atom_site_type_symbol"]] if "_atom_site_type_symbol" in col
               else r[col["_atom_site_label"]])
        el = _norm_symbol(raw)
        if mode == "auto":
            el = ion_key(el, _label_charge(raw))
        elif mode == "typed":
            el = ion_key(el, typed.get(el, 0))
        x = [_cif_float(r[col["_atom_site_fract_" + k]]) for k in "xyz"]
        o = _cif_float(r[col["_atom_site_occupancy"]]) if "_atom_site_occupancy" in col else 1.0
        mine = []
        for rot, tr in ops:
            y = [(v + t) % 1.0 for v, t in zip(_apply(rot, x), tr)]
            if not any(all(abs((p - q + 0.5) % 1.0 - 0.5) < 1e-3 for p, q in zip(y, z)) for z in mine):
                mine.append(y)
        for y in mine:
            sym.append(el)
            frac.append(y)
            occ.append(o)
    return lat, sym, frac, occ


def read_periodic(path, ions="none"):
    """(lattice[3, 3] rows in Angstrom, symbols, fractional[n, 3], occupancy[n])
    of a .cif, or of an .xyz / .mvm / .pdb that carries a lattice."""
    ext = os.path.splitext(path)[1].lower()
    if ext == ".cif":
        return read_cif(path, ions)
    lat = None
    with open(path) as f:
        lines = f.read().splitlines()
    if ext == ".xyz" and len(lines) > 1:
        m = re.search(r'lattice\s*=\s*"([^"]*)"', lines[1], re.I)
        if m:
            v = [float(t) for t in m.group(1).split()]
            if len(v) != 9:
                raise ValueError("Lattice= needs nine numbers")
            lat = [v[:3], v[3:6], v[6:]]
    elif ext == ".mvm":
        for k, ln in enumerate(lines):
            if ln.startswith("lattice_vectors:"):
                lat = [[float(t) for t in lines[k + j].split()[:3]] for j in (1, 2, 3)]
    elif ext == ".pdb":
        for ln in lines:
            if ln.startswith("CRYST1"):
                lat = cell_vectors(*(float(ln[s:e]) for s, e in
                                     ((6, 15), (15, 24), (24, 33), (33, 40), (40, 47), (47, 54))))
    if lat is None:
        raise ValueError("%s is not periodic: no lattice in it" % path)
    sym, xyz = read_structure(path)
    mode, typed = parse_ions(ions)
    if mode == "typed":
        sym = [ion_key(e, typed.get(e, 0)) for e in sym]
    elif mode == "auto" and ext == ".pdb":
        qs = [_label_charge("Xx" + ln[78:80].strip())
              for ln in lines if ln.startswith(("ATOM", "HETATM"))]
        sym = [ion_key(e, q) for e, q in zip(sym, qs)]
    inverse = _transposed(reciprocal(lat))
    return lat, sym, [_row_times(p, inverse) for p in xyz], [1.0] * len(sym)


def structure_factors2(sym, frac, occ, hkl, s, bfactor=0.0):
    """|F(hkl)|^2 = |sum_j occ_j f_j(s) exp(-B s^2) exp(2 pi i h.x_j)|^2, with
    s = sin(theta)/lambda = 1/(2d) per reflection."""
    return list(numerics("crystal", hkl=_flat(hkl), s=s, B=bfactor, **_crystal(_identity(), sym, frac, occ))["f2"])


def parse_hkl(text):
    """Three integers from "1 0 0" or "1,0,0"; None for an empty text or "none"."""
    t = str(text or "").replace(",", " ").split()
    if not t or t == ["none"]:
        return None
    try:
        v = tuple(int(x) for x in t)
    except ValueError:
        v = ()
    if len(v) != 3:
        raise ValueError("the direction needs three integers h k l, e.g. 0 0 1")
    if v == (0, 0, 0):
        raise ValueError("the direction 0 0 0 is no direction")
    return v


def march_dollase(cos_alpha, r):
    """March-Dollase factor P = (r^2 cos^2 a + sin^2 a / r)^(-3/2) for a plane
    normal at angle a to the preferred direction (Dollase 1986, J. Appl. Cryst.
    19, 267).  r = 1: no preferred orientation, r < 1 plates, r > 1 needles.
    Its mean over the sphere of directions is 1."""
    c2 = cos_alpha ** 2
    return (r * r * c2 + (1.0 - c2) / r) ** -1.5


def slit_factor(tt, mode, length=20.0, radius=240.0, angle=0.5):
    """Divergence-slit factor on the intensity at 2theta tt (degrees), the
    Bragg-Brentano geometry of Jenkins & Snyder, Introduction to X-ray Powder
    Diffractometry (Wiley 1996).  Fixed slit: the beam of angle `angle` (deg)
    covers R*angle/sin(theta) of the sample; above the overflow angle
    sin(theta_c) = R*angle/length that fits and the factor is 1, below it only
    length*sin(theta)/(R*angle) of the beam hits the sample.  Automatic slit:
    the slit follows theta so that the same length is lit, the intensity
    grows as sin(theta) (a fixed-slit pattern is the automatic one / sin(theta))."""
    sin_t = math.sin(math.radians(tt) / 2)
    if mode == "fixed":
        return min(1.0, sin_t / (radius * math.radians(angle) / length))
    return sin_t if mode == "auto" else 1.0


def apply_slit(refl, mode, length=20.0, radius=240.0, angle=0.5):
    """refl with the divergence-slit factor on every line, I_rel renormalised."""
    if mode == "none":
        return refl
    f = [slit_factor(t, mode, length, radius, angle) for t in refl["tt"]]
    rel = [i * x for i, x in zip(refl["I_rel"], f)]
    top = max(max(rel), 1e-300)
    return dict(refl, I=[i * x for i, x in zip(refl["I"], f)], I_rel=[100.0 * v / top for v in rel])


def powder_reflections(lat, sym, frac, occ, wavelength=CU_KA1, tt_min=5.0,
                       tt_max=90.0, bfactor=0.0, dtol=1e-4, pref=None, pref_r=1.0):
    """Reflections with 2theta in range, equal d merged: a dict of lists hkl
    (one representative), d, tt (degrees), F (|F|, root-mean-square over
    the merged reflections), mult, I (|F|^2 * mult * Lorentz-polarisation) and
    I_rel (largest = 100), sorted by 2theta.  pref = (h, k, l) with pref_r
    applies March-Dollase to every reflection of a merged line separately,
    so the symmetry equivalents are averaged."""
    more = {}
    if pref is not None and pref_r != 1.0:
        if pref_r <= 0:
            raise ValueError("the March-Dollase strength must be positive")
        more["pref"] = list(pref) + [pref_r]
    r = numerics("powder", wavelength=wavelength, range=[tt_min, tt_max], B=bfactor, dtol=dtol,
                 **_crystal(lat, sym, frac, occ), **more)
    if not len(r["d"]):
        raise ValueError("no reflections between %g and %g degrees" % (tt_min, tt_max))
    out = {k: list(r[k]) for k in ("d", "tt", "F", "I")}
    top = max(max(out["I"]), 1e-300)
    return dict(out, hkl=_triples(r["hkl"]), mult=[int(m) for m in r["mult"]], I_rel=[100.0 * i / top for i in out["I"]])


# Kalpha1/Kalpha2 wavelengths in Angstrom, as diffractometers record them so a
# calculated pattern lines up with a measured one: Cu as PANalytical .xrdml
# files give it (Bruker .brml rounds to 1.5406/1.54439), Mo 0.70930/0.71359.
# Co not checked against an instrument file. Ka2 has half Ka1's intensity; a
# measured file's own wavelengths take precedence over this table.
DOUBLETS = {"cu": (1.540598, 1.544426), "mo": (0.709300, 0.713590), "co": (1.788996, 1.792850)}
KA2_RATIO = 0.5


def add_kalpha2(refl, source, tt_max, ratio=KA2_RATIO):
    """refl (computed at the Ka1 wavelength of source) with every line repeated
    at the Ka2 wavelength: same d, 2theta from Bragg's law, I_rel * ratio, a
    "line" list of "Ka1"/"Ka2", sorted by 2theta.  Ka2 lines beyond tt_max go."""
    lam2 = DOUBLETS[source][1]
    n = len(refl["d"])
    lines = [(refl["tt"][k], "Ka1", k) for k in range(n)]
    for k, d in enumerate(refl["d"]):
        if lam2 / (2 * d) < 1.0:
            tt = 2 * math.degrees(math.asin(lam2 / (2 * d)))
            if tt <= tt_max:
                lines.append((tt, "Ka2", k))
    lines.sort(key=lambda v: v[0])
    r = {key: [v[k] for _, _, k in lines] for key, v in refl.items()}
    r["tt"] = [tt for tt, _, _ in lines]
    r["line"] = [name for _, name, _ in lines]
    r["I_rel"] = [i * (ratio if name == "Ka2" else 1) for i, name in zip(r["I_rel"], r["line"])]
    return r


# ---------------------------------------------- one reflection, step by step

ABSENT_F = 1e-3      # |F| / sum(f) below this is absent: 1e-6 in the intensity


def _wrap(x):
    """x moved by whole cells to -1/2 .. 1/2."""
    return x - round(x)


def _frac_text(v):
    f = Fraction(float(v)).limit_denominator(12)
    return str(f) if abs(float(f) - v) < 0.01 else "%.3f" % v


def _vec_text(v):
    return "(" + ", ".join(_frac_text(x) for x in v) + ")"


def _maps_onto_itself(lat, sym, frac, occ, rot, tr, tol):
    """Whether x -> rot x + tr puts every atom on one of its own kind."""
    # an atom within tol lies within tol * |a*| of the image in the first coordinate
    reach = tol * _norm(reciprocal(lat)[0]) + 1e-9
    for i, x in enumerate(frac):
        new = [v + t for v, t in zip(_apply(rot, x), tr)]
        if not any(sym[j] == sym[i] and abs(occ[j] - occ[i]) < 1e-3 and abs(_wrap(y[0] - new[0])) <= reach and
                   _norm(_row_times([_wrap(a - b) for a, b in zip(y, new)], lat)) < tol
                   for j, y in enumerate(frac)):
            return False
    return True


def lattice_rotations(lat):
    """Integer matrices, acting on fractional columns, that keep the lengths and
    angles of the cell; the identity first."""
    g = _times(lat, _transposed(lat))

    def product(u, v):
        return _dot(u, _apply(g, v))
    tol = 2e-3 * (g[0][0] + g[1][1] + g[2][2])
    # column j of a rotation is the image of axis j: same length first
    cols = [[v for v in itertools.product((-1, 0, 1), repeat=3) if abs(product(v, v) - g[j][j]) < tol]
            for j in range(3)]
    out = [_transposed([u, v, w]) for u in cols[0] for v in cols[1] if abs(product(u, v) - g[0][1]) <= tol
           for w in cols[2] if abs(product(u, w) - g[0][2]) < tol and abs(product(v, w) - g[1][2]) < tol]
    out.sort(key=lambda r: r != _identity())
    return out


def absence_reason(lat, sym, frac, occ, hkl, tol=0.02):
    """The symmetry operation that forbids hkl, as text, or None.

    An operation x -> R x + t gives F(h) = F(hR) exp(2 pi i h.t), so F = 0 where
    hR = h and h.t is no whole number.  The operations are looked for in the
    atoms themselves: a structure drawn in the Builder names no space group."""
    hkl = [int(v) for v in hkl]
    kinds = [(e, round(float(o), 3)) for e, o in zip(sym, occ)]
    rare = min(sorted(set(kinds)), key=kinds.count)
    same = [i for i, k in enumerate(kinds) if k == rare]
    for rot in lattice_rotations(lat):
        if _row_times(hkl, rot) != hkl:
            continue
        found = []
        image = _apply(rot, frac[same[0]])
        for i in same:
            tr = [(x - y) % 1.0 for x, y in zip(frac[i], image)]
            if abs(_wrap(_dot(hkl, tr))) > 0.05 and _maps_onto_itself(lat, sym, frac, occ, rot, tr, tol):
                found.append(tr)
        if found:
            return _absence_text(lat, sym, frac, occ, hkl, rot, found, tol)
    return None


def _absence_text(lat, sym, frac, occ, hkl, rot, found, tol):
    if rot == _identity():
        half = {(1, 1, 0): "C", (1, 0, 1): "B", (0, 1, 1): "A", (1, 1, 1): "I"}
        has = {n for v, n in half.items()
               if _maps_onto_itself(lat, sym, frac, occ, rot, [x / 2.0 for x in v], tol)}
        rule = {"A": "k + l", "B": "h + l", "C": "h + k", "I": "h + k + l"}
        if {"A", "B", "C"} <= has:
            return ("the cell is face-centred (F): only reflections with h, k and l "
                    "all even or all odd appear")
        for n in "IABC":
            if n in has and _dot(hkl, [k for k, v in half.items() if v == n][0]) % 2:
                return ("the cell is %s-centred: only reflections with %s even appear"
                        % ("body (I)" if n == "I" else n, rule[n]))
        t = found[0]
        return ("every atom is repeated at %s: hx + ky + lz changes by %s, not a whole number"
                % (_vec_text(t), _frac_text(_dot(hkl, t))))
    order, power = 1, rot
    total = _identity()
    while power != _identity():
        total = [[x + y for x, y in zip(u, v)] for u, v in zip(total, power)]
        power = _times(power, rot)
        order += 1
    # the part of the translation along the axis or in the plane; whole cells
    # added to t may leave it longer than needed, so the shortest is taken
    w = min(([x / order for x in _apply(total, [a + b for a, b in zip(found[0], s)])]
             for s in itertools.product((-1, 0, 1), repeat=3)),
            key=lambda v: (round(_norm(_row_times(v, lat)), 4), tuple(-round(x, 4) for x in v)))
    what = "a glide plane" if _det(rot) < 0 else "a %d-fold screw axis" % order
    return ("%s shifts the atoms by %s: hx + ky + lz changes by %s, not a whole number"
            % (what, _vec_text(w), _frac_text(_dot(hkl, w))))


def _spacing_steps(lat, hkl, g):
    """The formula of 1/d^2 for this cell, and the same with its numbers."""
    a, b, c = (_norm(v) for v in lat)
    cos = [_dot(lat[1], lat[2]) / (b * c), _dot(lat[0], lat[2]) / (a * c), _dot(lat[0], lat[1]) / (a * b)]
    h, k, l = (int(v) for v in hkl)

    def near(x, y):
        return abs(x - y) < 1e-4 * abs(y)
    square = all(abs(v) < 1e-5 for v in cos)
    if square and near(a, b) and near(b, c):
        return ("1/d² = (h² + k² + l²) / a²",
                "(%d + %d + %d) / %.4f²" % (h * h, k * k, l * l, a))
    if square:
        return ("1/d² = h²/a² + k²/b² + l²/c²",
                "%d/%.4f² + %d/%.4f² + %d/%.4f²" % (h * h, a, k * k, b, l * l, c))
    if near(a, b) and abs(cos[0]) < 1e-5 and abs(cos[1]) < 1e-5 and abs(cos[2] + 0.5) < 1e-5:
        return ("1/d² = (4/3)(h² + hk + k²) / a² + l²/c²",
                "(4/3)(%d + %d + %d) / %.4f² + %d/%.4f²"
                % (h * h, h * k, k * k, a, l * l, c))
    rec = reciprocal(lat)
    return ("1/d² = h²a*² + k²b*² + l²c*² + 2hk a*·b* + 2hl a*·c* + 2kl b*·c*",
            " + ".join("%d×(%.5f)" % (n, _dot(rec[i], rec[j])) for n, i, j in
                       ((h * h, 0, 0), (k * k, 1, 1), (l * l, 2, 2),
                        (2 * h * k, 0, 1), (2 * h * l, 0, 2), (2 * k * l, 1, 2))))


def reflection_steps(lat, sym, frac, occ, hkl, wavelength=CU_KA1, bfactor=0.0, dtol=1e-4):
    """Every number between the cell and the intensity of one reflection."""
    hkl = [int(v) for v in hkl]
    if not any(hkl):
        raise ValueError("0 0 0 is the direct beam, not a reflection")
    if wavelength <= 0:
        raise ValueError("the wavelength must be above 0 Å")
    g = _norm(_row_times(hkl, reciprocal(lat)))
    d, s = 1.0 / g, g / 2.0
    formula, numbers = _spacing_steps(lat, hkl, g)
    sin_t = wavelength * s
    r = {"hkl": hkl, "wavelength": wavelength, "B": bfactor,
         "cell": [_norm(v) for v in lat],
         "d_formula": formula, "d_numbers": numbers, "inv_d2": g * g, "d": d,
         "s": s, "sin_theta": sin_t, "two_theta": None, "LP": None, "I": None}
    damp = math.exp(-bfactor * s * s)
    r["atoms"] = []
    for i, x in enumerate(frac):
        f, turns = form_factor(sym[i], s) * damp, _dot(x, hkl)
        r["atoms"].append({"n": i + 1, "element": sym[i], "x": list(x), "occupancy": occ[i], "f": f,
                           "turns": turns, "phase": 360.0 * (turns % 1.0),
                           "A": occ[i] * f * math.cos(2 * math.pi * turns),
                           "B": occ[i] * f * math.sin(2 * math.pi * turns)})
    size = sum(t["occupancy"] * t["f"] for t in r["atoms"])
    r["A"], r["Bsum"] = sum(t["A"] for t in r["atoms"]), sum(t["B"] for t in r["atoms"])
    r["F2"] = r["A"] ** 2 + r["Bsum"] ** 2
    r["F"] = math.sqrt(r["F2"])
    # all hkl with this d share the powder line, whether or not |F| is equal
    f2 = numerics("crystal", gmax=1.0 / (d - dtol) if d > dtol else 1.001 * g, line=[d, dtol, s], B=bfactor,
                  **_crystal(lat, sym, frac, occ))["f2"]
    r["multiplicity"] = len(f2)
    r["same_F"] = sum(abs(v - r["F2"]) <= 1e-3 * max(r["F2"], 1e-6 * size ** 2) for v in f2)
    r["F2_line"] = sum(f2)
    r["absent"] = r["F"] < ABSENT_F * size
    r["reason"] = absence_reason(lat, sym, frac, occ, hkl) if r["absent"] else None
    r["centre_at_origin"] = _maps_onto_itself(lat, sym, frac, occ, [[-x for x in v] for v in _identity()],
                                              [0.0] * 3, 0.02)
    if sin_t < 1.0:
        th = math.asin(sin_t)
        r["two_theta"] = math.degrees(2 * th)
        r["LP"] = (1 + math.cos(2 * th) ** 2) / (math.sin(th) ** 2 * math.cos(th))
        r["I"] = r["F2_line"] * r["LP"]
    return r


def reflection_text(r, most=200):
    """reflection_steps() as the lines a student would write."""
    h, k, l = r["hkl"]
    out = ["Reflection (%d %d %d)" % (h, k, l), "", "1. Bragg's law"]
    out.append("   %s" % r["d_formula"])
    out.append("        = %s = %.6f Å⁻²" % (r["d_numbers"], r["inv_d2"]))
    out.append("   d = %.4f Å" % r["d"])
    out.append("   sin θ / λ = 1 / (2d) = 1 / (2 × %.4f) = %.4f Å⁻¹" % (r["d"], r["s"]))
    out.append("   sin θ = λ / (2d) = %.5f / (2 × %.4f) = %.5f" % (r["wavelength"], r["d"], r["sin_theta"]))
    if r["two_theta"] is None:
        out.append("   sin θ cannot be 1 or more here: this wavelength is too long for the reflection.")
    else:
        out.append("   θ = %.3f°, 2θ = %.3f°" % (r["two_theta"] / 2, r["two_theta"]))
    out += ["", "2. Structure factor, atom by atom",
            "   phase φ = 2π(hx + ky + lz), A = f cos φ, B = f sin φ (f in electrons)"]
    if r["B"]:
        out.append("   f includes the thermal factor exp(-B (sin θ / λ)²), B = %g Å²" % r["B"])
    part = any(abs(t["occupancy"] - 1) > 1e-6 for t in r["atoms"])
    if part:
        out.append("   A and B are multiplied by the occupancy")

    def num(v, spec):          # no "-0.000"
        t = spec % v
        return (spec % 0.0) if float(t) == 0 else t
    out.append("   %4s %-3s %7s %7s %7s %s%8s %9s %8s %9s %9s"
               % ("atom", "", "x", "y", "z", "  occ. " if part else "", "f", "hx+ky+lz", "φ / °", "A", "B"))
    for t in r["atoms"][:most]:
        out.append("   %4d %-3s %s %s %s %s%8.3f %s %8.1f %s %s" % (
            (t["n"], t["element"]) + tuple(num(round(v, 4) % 1.0, "%7.4f") for v in t["x"]) +
            ("%6.3f " % t["occupancy"] if part else "", t["f"], num(t["turns"], "%9.4f"),
             round(t["phase"], 1) % 360.0, num(t["A"], "%9.3f"), num(t["B"], "%9.3f"))))
    rest = r["atoms"][most:]
    if rest:
        out.append("   and %d more atoms: A %.3f, B %.3f"
                   % (len(rest), sum(t["A"] for t in rest), sum(t["B"] for t in rest)))
    out.append("   sum: A = %s, B = %s" % (num(r["A"], "%.3f"), num(r["Bsum"], "%.3f")))
    if r["centre_at_origin"]:
        out.append("   B is zero because every atom at x, y, z has a partner at -x, -y, -z.")
    out.append("   |F|² = A² + B² = %.3f, |F| = %.3f" % (r["F2"], r["F"]))
    out.append("")
    if r["reason"]:
        out.append("   Systematically absent because %s." % r["reason"])
        out.append("")
    elif r["absent"]:
        out.append("   Absent: the contributions of these atoms cancel. No symmetry operation that "
                   "forbids it was found;")
        out.append("   it follows from where the atoms sit.")
        out.append("")
    out.append("3. Powder line")
    out.append("   multiplicity m = %d (reflections with this d, all on one ring)" % r["multiplicity"])
    if r["same_F"] != r["multiplicity"]:
        out.append("   only %d of them have this |F|²; the sum of |F|² over the line is %.3f"
                   % (r["same_F"], r["F2_line"]))
    if r["LP"] is not None:
        out.append("   LP = (1 + cos² 2θ) / (sin² θ cos θ) = %.3f" % r["LP"])
        out.append("   I = %s × LP = %.4g" % ("m |F|²" if r["same_F"] == r["multiplicity"]
                                               else "Σ|F|²", r["I"]))
    return "\n".join(out)


def run_reflection(a):
    lat, sym, frac, occ = read_periodic(a.structure, a.ions)
    wl = DOUBLETS[a.source][0] if a.source else a.wavelength
    r = reflection_steps(lat, sym, frac, occ, a.hkl, wl, a.B, a.dtol)
    text = json.dumps(r) if a.json else reflection_text(r)
    if a.out:
        with open(a.out, "w", encoding="utf-8") as f:
            f.write(text + "\n")
    else:
        print(text)
    return 0


def peak_area(fwhm, eta):
    """Area of the peak of unit height used below: the Lorentzian part
    pi/2 * fwhm, the Gaussian part fwhm * sqrt(pi / ln 2) / 2."""
    return fwhm * (eta * math.pi / 2 + (1 - eta) * 0.5 * math.sqrt(math.pi / math.log(2)))


def _peaks(refl, tt, fwhm, eta):
    return numerics("peaks", tt=tt, position=refl["tt"], intensity=refl["I_rel"], fwhm=fwhm, eta=eta)["y"]


def powder_pattern(refl, tt_min=5.0, tt_max=90.0, fwhm=0.1, eta=0.5, step=0.01, keep_area=False):
    """(two_theta grid, intensity with the largest value 100): a pseudo-Voigt
    of the same FWHM and mixing eta (1 = Lorentzian) on every reflection.
    keep_area: every peak keeps its area when fwhm or eta change, the scale
    being the one that puts the largest value of the default shape
    (0.1, 0.5) at 100; a wider peak is then lower."""
    tt = arange(tt_min, tt_max + step / 2, step)
    y = _peaks(refl, tt, fwhm, eta)
    scale = 1.0
    top = max(y)
    if keep_area:
        scale = peak_area(0.1, 0.5) / peak_area(fwhm, eta)
        top = max(_peaks(refl, tt, 0.1, 0.5))
    return tt, [100.0 * scale * v / max(top, 1e-300) for v in y]


def _read_xrdml(text):
    """PANalytical .xrdml: the first scan's 2θ positions (start/end or a
    list) and its intensities or counts."""
    import xml.etree.ElementTree as ET
    root = ET.fromstring(text)
    def tag(e):
        return e.tag.rsplit("}", 1)[-1]
    for scan in root.iter():
        if tag(scan) != "scan":
            continue
        pts = next((e for e in scan.iter() if tag(e) == "dataPoints"), None)
        if pts is None:
            continue
        ys, tt = None, None
        for e in pts.iter():
            if tag(e) in ("intensities", "counts") and e.text and ys is None:
                ys = [float(v) for v in e.text.split()]
        for pos in pts.iter():
            if tag(pos) == "positions" and pos.get("axis") == "2Theta":
                kids = {tag(k): k for k in pos}
                if "listPositions" in kids:
                    tt = [float(v) for v in kids["listPositions"].text.split()]
                elif "startPosition" in kids and ys:
                    a, b = float(kids["startPosition"].text), float(kids["endPosition"].text)
                    n = len(ys)
                    tt = [a + (b - a) * i / max(n - 1, 1) for i in range(n)]
        if ys and tt and len(ys) == len(tt):
            return tt, ys
    raise ValueError("no 2θ scan with intensities in this .xrdml file")


def _read_brml(path):
    """Bruker .brml (a zip of XML): the first RawData*.xml's Datum rows,
    2θ in the third field and counts in the last; -9999 marks a point that
    was never measured (route as ~/research projects' brml_export does)."""
    import zipfile
    import xml.etree.ElementTree as ET
    with zipfile.ZipFile(path) as z:
        raws = sorted(n for n in z.namelist() if re.search(r"RawData\d+\.xml$", n))
        for name in raws:
            x, y = [], []
            for d in ET.fromstring(z.read(name)).iter("Datum"):
                v = d.text.split(",")
                if float(v[-1]) != -9999:
                    x.append(float(v[2]))
                    y.append(float(v[-1]))
            if len(x) > 1:
                return x, y
    raise ValueError("no measured points in this .brml file")


def read_measured(path):
    """A measured powder pattern: PANalytical .xrdml, Bruker .brml, or two
    text columns 2θ, intensity (blank, comma, semicolon or tab separated).
    The format is told from the content, not the file name."""
    with open(path, "rb") as f:
        head = f.read(4096)
    if head[:2] == b"PK":
        x, y = _read_brml(path)
    elif b"xrdMeasurement" in head:
        with open(path, encoding="utf-8", errors="replace") as f:
            x, y = _read_xrdml(f.read())
    else:
        x, y = [], []
        with open(path, encoding="utf-8", errors="replace") as f:
            for ln in f:
                w = re.split(r"[,\s;]+", ln.strip())
                try:
                    x.append(float(w[0]))
                    y.append(float(w[1]))
                except (ValueError, IndexError):
                    continue
        if len(x) < 2:
            raise ValueError("no two-column data (2θ, intensity) in %s; readable are "
                             "text columns, .xrdml and .brml" % os.path.basename(path))
    o = sorted(range(len(x)), key=lambda k: x[k])
    return [x[k] for k in o], [y[k] for k in o]


_DIGITS = {"0": "111101101101111", "1": "010110010010111", "2": "111001111100111",
           "3": "111001111001111", "4": "101101111001001", "5": "111100111001111",
           "6": "111100111101111", "7": "111001001001001", "8": "111101111101111",
           "9": "111101111001111", ".": "000000000000010"}

# 5x7 glyphs (rows of five bits) for the axis titles and labels
_G57 = {
    "a": "00000 00000 01110 00001 01111 10001 01111",
    "b": "10000 10000 11110 10001 10001 10001 11110",
    "c": "00000 00000 01110 10000 10000 10001 01110",
    "d": "00001 00001 01111 10001 10001 10001 01111",
    "e": "00000 00000 01110 10001 11111 10000 01110",
    "h": "10000 10000 11110 10001 10001 10001 10001",
    "i": "00100 00000 01100 00100 00100 00100 01110",
    "k": "10000 10000 10010 10100 11000 10100 10010",
    "l": "01000 01000 01000 01000 01000 01000 01000",
    "n": "00000 00000 10110 11001 10001 10001 10001",
    "s": "00000 00000 01111 10000 01110 00001 11110",
    "t": "01000 01000 11100 01000 01000 01001 00110",
    "v": "00000 00000 10001 10001 10001 01010 00100",
    "y": "00000 00000 10001 10001 01111 00001 01110",
    "R": "11110 10001 10001 11110 10100 10010 10001",
    "I": "01110 00100 00100 00100 00100 00100 01110",
    "F": "11111 10000 10000 11110 10000 10000 10000",
    "\u03b8": "01110 10001 10001 11111 10001 10001 01110",
    "\u00b0": "01100 10010 10010 01100 00000 00000 00000",
    "*": "00000 00100 10101 01110 10101 00100 00000",
    "(": "00010 00100 01000 01000 01000 00100 00010",
    ")": "01000 00100 00010 00010 00010 00100 01000",
    "-": "00000 00000 00000 11111 00000 00000 00000",
    " ": "00000 00000 00000 00000 00000 00000 00000",
    "0": "01110 10001 10011 10101 11001 10001 01110",
    "1": "00100 01100 00100 00100 00100 00100 01110",
    "2": "01110 10001 00001 00110 01000 10000 11111",
    "3": "11110 00001 00001 01110 00001 00001 11110",
    "4": "00010 00110 01010 10010 11111 00010 00010",
    "5": "11111 10000 11110 00001 00001 10001 01110",
    "6": "00110 01000 10000 11110 10001 10001 01110",
    "7": "11111 00001 00010 00100 01000 01000 01000",
    "8": "01110 10001 10001 01110 10001 10001 01110",
    "9": "01110 10001 10001 01111 00001 00010 01100",
    ".": "00000 00000 00000 00000 00000 01100 01100",
}


class Picture:
    """An 8-bit picture, one or three bytes a pixel, white at first."""

    def __init__(self, width, height, depth=3):
        self.width, self.height, self.depth = width, height, depth
        self.data = bytearray(b"\xff") * (width * height * depth)

    def fill(self, x0, x1, y0, y1, color):
        """The pixels x0..x1-1, y0..y1-1 that lie inside the picture."""
        x0, x1 = max(x0, 0), min(x1, self.width)
        if x1 <= x0:
            return
        row = bytes(color) * (x1 - x0)
        for y in range(max(y0, 0), min(y1, self.height)):
            at = (y * self.width + x0) * self.depth
            self.data[at:at + len(row)] = row

    def write(self, path):
        """As a PNG, by zlib only: no imaging library."""
        n = self.width * self.depth
        raw = b"".join(b"\x00" + self.data[k:k + n] for k in range(0, len(self.data), n))

        def chunk(tag, data):
            c = struct.pack(">I", len(data)) + tag + data
            return c + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
        with open(path, "wb") as f:
            f.write(b"\x89PNG\r\n\x1a\n" +
                    chunk(b"IHDR", struct.pack(">IIBBBBB", self.width, self.height, 8, 2 if self.depth == 3 else 0,
                                               0, 0, 0)) +
                    chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def draw_text(img, text, x, y, scale=2, color=(60, 60, 60), vertical=False):
    """Draw text with the 5x7 font at pixel (x, y) = top left (vertical: read
    bottom to top, (x, y) the top left of the rotated block)."""
    x, y = max(x, 0), max(y, 0)
    width = text_width(text, scale)
    for n, ch in enumerate(text):
        for r, row in enumerate(_G57.get(ch, "").split()):
            for c, bit in enumerate(row):
                if bit == "1":
                    along, down = (n * 6 + c) * scale, r * scale
                    if vertical:
                        img.fill(x + down, x + down + scale, y + width - along - scale, y + width - along, color)
                    else:
                        img.fill(x + along, x + along + scale, y + down, y + down + scale, color)


def text_width(text, scale=2):
    return len(text) * 6 * scale


def draw_line(img, x0, y0, x1, y1, color):
    """One-pixel line, all pixels along the longer axis (no gaps)."""
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    for i in range(n + 1):
        x, y = round(x0 + i * ((x1 - x0) / n)), round(y0 + i * ((y1 - y0) / n))
        img.fill(x, x + 1, y, y + 1, color)


def plot_powder(path, tt, y, measured=None, size=(1000, 480)):
    """The pattern as a PNG with 2theta ticks; calculated in blue, measured in
    red (NaN where there is none).  The tick labels use a 3x5 digit font."""
    w, h = size
    img = Picture(w, h)
    black = (0, 0, 0)
    l, r, t, b = 80, w - 20, 20, h - 60
    x0, x1 = tt[0], tt[-1]
    ymax = 105.0

    def px(v):
        return round(l + (v - x0) / (x1 - x0) * (r - l))

    def py(v):
        return round(b - (v / ymax) * (b - t))

    def text(s, x, yy, scale=2):
        for ch in s:
            for k, c in enumerate(_DIGITS.get(ch, "")):
                if c == "1":
                    img.fill(x + (k % 3) * scale, x + (k % 3 + 1) * scale,
                             yy + (k // 3) * scale, yy + (k // 3 + 1) * scale, (60, 60, 60))
            x += 4 * scale
    for yy in (t, b):
        img.fill(l, r + 1, yy, yy + 1, black)
    for x in (l, r):
        img.fill(x, x + 1, t, b + 1, black)
    step = next(s for s in (1, 2, 5, 10, 20, 50) if (x1 - x0) / s <= 12)
    for v in arange(math.ceil(x0 / step) * step, x1 + 1e-9, step):
        img.fill(px(v), px(v) + 1, b, b + 6, black)
        lab = "%g" % v
        text(lab, px(v) - 4 * len(lab), b + 12)
    for v in (0, 25, 50, 75, 100):
        img.fill(l - 6, l + 1, py(v), py(v) + 1, black)
        lab = "%d" % v
        text(lab, l - 10 - 8 * len(lab), py(v) - 5)
    for curve, color in ((measured, (205, 40, 40)), (y, (20, 60, 170))):
        if curve is None:
            continue
        top = {}                # the largest value of each column of pixels
        for a, v in zip(tt, curve):
            if math.isfinite(v):
                c = min(max(px(a), l), r)
                top[c] = max(v, top.get(c, v))
        points = [(c, py(min(v, ymax))) for c, v in sorted(top.items())]
        for p, q in zip(points, points[1:]):
            draw_line(img, *p, *q, color)
    title = "2θ (°)"
    draw_text(img, title, (l + r) // 2 - text_width(title) // 2, h - 22, 2)
    ytitle = "Relative intensity"
    draw_text(img, ytitle, 6, (t + b) // 2 - text_width(ytitle) // 2, 2, vertical=True)
    img.write(path)


def on_grid(path, tt, tt_min, tt_max):
    """A measured pattern on the grid tt, its largest value in the range 100;
    NaN outside the measurement."""
    mx, my = read_measured(path)
    inside = [v for x, v in zip(mx, my) if tt_min <= x <= tt_max]
    if not inside:
        raise ValueError("%s has no points between %g and %g degrees" % (path, tt_min, tt_max))
    top = max(inside)
    if top <= 0:
        raise ValueError("the measured pattern needs a positive intensity in the requested range")
    out, k = [], 0
    for t in tt:
        while k + 1 < len(mx) and mx[k + 1] <= t:
            k += 1
        if not mx[0] <= t <= mx[-1]:
            out.append(math.nan)
        elif k + 1 == len(mx) or mx[k] == t:
            out.append(my[k] / top * 100.0)
        else:
            a, b = my[k] / top * 100.0, my[k + 1] / top * 100.0
            out.append((b - a) / (mx[k + 1] - mx[k]) * (t - mx[k]) + a)
    return out


def write_pattern(path, tt, y, measured, angle, number):
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["two_theta", "intensity"] + (["measured"] if measured else []))
        for k, t in enumerate(tt):
            row = [angle % t, number % y[k]]
            if measured:
                row.append(number % measured[k] if math.isfinite(measured[k]) else "")
            w.writerow(row)


def run_powder(a):
    lat, sym, frac, occ = read_periodic(a.structure, a.ions)
    t0 = time.time()
    doublet = a.doublet
    if doublet is None:
        doublet = a.source is not None
    if doublet and not a.source:
        raise ValueError("--doublet needs --source cu, mo or co")
    wl = DOUBLETS[a.source][0] if doublet else a.wavelength
    refl = powder_reflections(lat, sym, frac, occ, wl, a.tt_min, a.tt_max, a.B, a.dtol,
                              parse_hkl(a.pref), a.pref_r)
    if doublet:
        refl = add_kalpha2(refl, a.source, a.tt_max)
    if a.slit != "none" and not (a.sample_length > 0 and a.radius > 0 and a.slit_angle > 0):
        raise ValueError("sample length, goniometer radius and slit angle must be positive")
    refl = apply_slit(refl, a.slit, a.sample_length, a.radius, a.slit_angle)
    tt, y = powder_pattern(refl, a.tt_min, a.tt_max, a.fwhm, a.eta, a.step, a.keep_area)
    meas = on_grid(a.measured, tt, a.tt_min, a.tt_max) if a.measured else None
    shown = [k for k, i in enumerate(refl["I_rel"]) if i >= a.min_intensity]
    rows = [("h", "k", "l", "d", "two_theta", "F", "mult", "I_rel") + (("line",) if doublet else ())]
    for k in shown:
        rows.append(tuple(["%d" % v for v in refl["hkl"][k]] +
                          ["%.5f" % refl["d"][k], "%.4f" % refl["tt"][k], "%.4f" % refl["F"][k],
                           "%d" % refl["mult"][k], "%.4f" % refl["I_rel"][k]] +
                          ([refl["line"][k]] if doublet else [])))
    if a.table:
        with open(a.table, "w", newline="") as f:
            csv.writer(f).writerows(rows)
    for out in a.out or []:
        ext = os.path.splitext(out)[1].lower()
        if ext == ".png":
            plot_powder(out, tt, y, meas)
        elif ext == ".csv":
            write_pattern(out, tt, y, meas, "%.2f", "%.5g")
        else:
            raise ValueError("--out: unknown extension %r (png, csv)" % ext)
    info = {"atoms": len(sym), "wavelength": wl, "doublet": bool(doublet), "two_theta": [a.tt_min, a.tt_max],
            "fwhm": a.fwhm, "eta": a.eta, "B": a.B, "pref": parse_hkl(a.pref), "pref_r": a.pref_r,
            "slit": a.slit, "reflections": len(shown),
            "lattice": [[round(v, 6) for v in row] for row in lat],
            "seconds": round(time.time() - t0, 2)}
    if a.json:
        info["table"] = [{"hkl": refl["hkl"][k], "d": refl["d"][k],
                          "two_theta": refl["tt"][k], "F": refl["F"][k],
                          "mult": refl["mult"][k], "I_rel": refl["I_rel"][k],
                          **({"line": refl["line"][k]} if doublet else {})} for k in shown]
        print(json.dumps(info))
    else:
        print("%d atoms, %d reflections between %g and %g° 2θ (%g Å)" % (
            info["atoms"], len(shown), a.tt_min, a.tt_max, wl))
        fmt = "%4s %4s %4s %9s %9s %9s %5s %8s" + (" %5s" if doublet else "")
        print(fmt % rows[0])
        for row in rows[1:]:
            print(fmt % row)
    return 0


# ------------------------------------------------------ factors against 2 theta

def species_key(text):
    """Table key for "Na+", "Cl-", "O2-", "Fe": the ion when the table has it,
    else the neutral atom (the second value says it fell back)."""
    el = _norm_symbol(text)
    q = _label_charge("Xx" + text.strip()[len(el):]) if text.strip()[len(el):] else 0
    key = ion_key(el, q)
    return key, bool(q) and key == el


def lp_single(tt):
    """Lorentz-polarisation factor of a rotating single crystal,
    (1 + cos^2 2theta) / sin 2theta; 2theta in degrees."""
    x = math.radians(tt)
    return (1 + math.cos(x) ** 2) / math.sin(x)


def lp_powder(tt):
    """Lorentz-polarisation factor of a powder line, as in the pattern:
    (1 + cos^2 2theta) / (sin^2 theta cos theta)."""
    x = math.radians(tt)
    return (1 + math.cos(x) ** 2) / (math.sin(x / 2) ** 2 * math.cos(x / 2))


def factor_curves(species, tt, wavelength):
    """{"s": sin(theta)/lambda, "f": {name: f}, "LP_single", "LP_powder"} on the
    2theta grid tt (degrees)."""
    s = [math.sin(math.radians(t / 2)) / wavelength for t in tt]
    return {"two_theta": tt, "s": s,
            "f": {k: [form_factor(k, v) for v in s] for k in species},
            "LP_single": [lp_single(t) for t in tt], "LP_powder": [lp_powder(t) for t in tt]}


def run_factors(a):
    wl = DOUBLETS[a.source][0] if a.source else a.wavelength
    names = [n for n in re.split(r"[,\s]+", a.species) if n]
    if not names and a.structure:
        names = list(dict.fromkeys(read_periodic(a.structure, a.ions)[1]))
    if not names:
        names = ["Na+", "Cl-"]
    species, notes = [], []
    for n in names:
        key, fell = species_key(n)
        if fell:
            notes.append("%s is not in the table: the neutral atom %s is used" % (n, key))
        if key not in species:
            species.append(key)
    if not 0 < a.tt_min < a.tt_max < 180 or a.step <= 0:
        raise ValueError("2theta must satisfy 0 < min < max < 180 and the step be positive")
    if math.sin(math.radians(a.tt_max / 2)) / wl > 2.0:
        notes.append("sin theta/lambda is beyond the range of the fit (2 per angstrom)")
    tt = arange(a.tt_min, a.tt_max + a.step / 2, a.step)
    c = factor_curves(species, tt, wl)
    head = ["two_theta", "sin_theta_over_lambda"] + ["f_" + k for k in species] + ["LP_single", "LP_powder"]
    rows = [[tt[i], c["s"][i]] + [c["f"][k][i] for k in species] + [c["LP_single"][i], c["LP_powder"][i]]
            for i in range(len(tt))]
    for out in a.out or []:
        if os.path.splitext(out)[1].lower() != ".csv":
            raise ValueError("--out: only .csv is written for the factors")
        with open(out, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(head)
            for r in rows:
                w.writerow(["%.4f" % r[0], "%.5f" % r[1]] + ["%.5g" % v for v in r[2:]])
    if a.json:
        print(json.dumps({"wavelength": wl, "species": species, "notes": notes, "columns": head,
                          "rows": [[float(v) for v in r] for r in rows]}))
        return 0
    for n in notes:
        print("Note: " + n, file=sys.stderr)
    print("Wavelength %g A. f in electrons; LP single crystal = (1 + cos^2 2t)/sin 2t, "
          "powder = (1 + cos^2 2t)/(sin^2 t cos t)." % wl)
    # Thousands of rows through a small pipe took the diffraction pane seconds.
    if a.out:
        return 0
    fmt = "%8s %9s" + " %9s" * (len(head) - 2)
    print(fmt % tuple(["2theta", "s"] + head[2:]))
    for r in rows:
        print(fmt % tuple(["%.2f" % r[0], "%.4f" % r[1]] + ["%.4g" % v for v in r[2:]]))
    return 0


# --------------------------------------------------------------- Debye sum

DEBYE_DIRECT_LIMIT = 300
DEBYE_BIN_WIDTH = 0.002


def debye_intensity(symbols, xyz, q, occupancy=None, bfactor=0.0, method="auto"):
    """Orientational average sum_ij f_i f_j sinc(q r_ij), including self terms.

    q is 4*pi*sin(theta)/lambda in inverse Angstrom. Above 300 atoms,
    element-pair distances are rounded to 0.002 A bin centres. Occupancies
    multiply amplitudes, as in structure_factors2; no periodic images or LP.
    """
    n = len(symbols)
    occ = [1.0] * n if occupancy is None else occupancy
    if (not n or len(xyz) != n or any(len(p) != 3 for p in xyz) or not len(q) or
            len(occ) != n or not all(math.isfinite(v) for v in _flat(xyz)) or
            not all(math.isfinite(v) and v >= 0 for v in [*q, *occ, bfactor])):
        raise ValueError("Debye needs finite coordinates, nonnegative q, occupancies and B")
    if method == "auto":
        method = "direct" if n <= DEBYE_DIRECT_LIMIT else "histogram"
    if method not in ("direct", "histogram"):
        raise ValueError("Debye method must be auto, direct or histogram")
    return list(numerics("debye", xyz=_flat(xyz), occ=occ, q=q, B=bfactor,
                         bin=DEBYE_BIN_WIDTH if method == "histogram" else 0, **_kinds(symbols))["I"])


def run_debye(a):
    t0 = time.time()
    if (not all(math.isfinite(v) for v in (a.wavelength, a.tt_min, a.tt_max, a.step, a.B)) or
            a.wavelength <= 0 or a.step <= 0 or a.B < 0 or
            not 0 <= a.tt_min < a.tt_max < 180 or a.step > a.tt_max - a.tt_min):
        raise ValueError("Debye needs wavelength/step > 0, B >= 0 and 0 <= tt-min < tt-max < 180")
    if os.path.splitext(a.structure)[1].lower() == ".cif":
        lat, sym, frac, occ = read_periodic(a.structure)
        xyz = [_row_times(x, lat) for x in frac]
    else:
        sym, xyz = read_structure(a.structure)
        occ = [1.0] * len(sym)
    idx = parse_selection(a.select, len(sym))
    sym, xyz, occ = ([v[i] for i in idx] for v in (sym, xyz, occ))
    doublet = a.source is not None if a.doublet is None else a.doublet
    if doublet and not a.source:
        raise ValueError("--doublet needs --source cu, mo or co")
    wl = DOUBLETS[a.source][0] if a.source else a.wavelength
    tt = [t for t in arange(a.tt_min, a.tt_max + a.step * 0.5, a.step) if t <= a.tt_max + 1e-9]
    q = [4 * math.pi * math.sin(math.radians(t / 2)) / wl for t in tt]
    raw = debye_intensity(sym, xyz, q, occ, a.B)
    if doublet:
        second = debye_intensity(sym, xyz, [v * wl / DOUBLETS[a.source][1] for v in q], occ, a.B)
        raw = [(u + KA2_RATIO * v) / (1 + KA2_RATIO) for u, v in zip(raw, second)]
    top = max(max(raw), 1e-300)
    y = [100 * v / top for v in raw]
    meas = on_grid(a.measured, tt, a.tt_min, a.tt_max) if a.measured else None
    for out in a.out or []:
        ext = os.path.splitext(out)[1].lower()
        if ext == ".png":
            plot_powder(out, tt, y, meas)
        elif ext == ".csv":
            write_pattern(out, tt, y, meas, "%.8g", "%.8g")
        else:
            raise ValueError("--out: unknown extension %r (png, csv)" % ext)
    method = "direct" if len(sym) <= DEBYE_DIRECT_LIMIT else "histogram"
    info = {"atoms": len(sym), "wavelength": wl, "doublet": bool(doublet),
            "two_theta": [a.tt_min, a.tt_max], "B": a.B, "method": method,
            "bin_width": DEBYE_BIN_WIDTH if method == "histogram" else 0,
            "seconds": round(time.time() - t0, 2)}
    if a.json:
        info.update({"angles": tt, "q": q, "raw_intensity": raw, "intensity": y})
        print(json.dumps(info))
    else:
        description = "direct sum" if method == "direct" else "distance histogram (0.002 A bins)"
        print("%d atoms, Debye %s, %g to %g degrees (%g A)" %
              (len(sym), description, a.tt_min, a.tt_max, wl))
    return 0


# ----------------------------------------------------------- single crystal

def layer_reflections(lat, sym, frac, occ, zone, offset, dmin=1.0, wavelength=None,
                      bfactor=0.0, scale_to="crystal"):
    """Reciprocal-lattice layer {hkl: zone . hkl = offset}, zone = [u v w] the
    direct-lattice direction the layer is perpendicular to (hk0: [0 0 1], offset
    0).  |G| = 1/d is limited to 1/dmin and, if a wavelength is given, to the
    Ewald limit 2/lambda.  Returns hkl, xy (in-plane position,
    1/Angstrom, origin at the layer's foot point), d, F (|F|), I (|F|^2), the
    in-plane (a*, b*, c*) projections, the layer's height above the origin and
    imax, the strongest |F|^2 of the whole crystal within the same |G|: the one
    scale every layer is drawn on, so layers and crystals compare.
    The origin (000) is left out."""
    zone = [int(v) for v in zone]
    if not any(zone):
        raise ValueError("the zone axis [u v w] must not be 0 0 0")
    recip = reciprocal(lat)
    gmax = 1.0 / dmin
    if wavelength:
        gmax = min(gmax, 2.0 / wavelength)
    t = _row_times(zone, lat)
    nrm = _unit(t)
    height = offset / _norm(t)
    if height > gmax:
        raise ValueError("layer %d is beyond the resolution limit" % offset)
    # in-plane reciprocal axes (those perpendicular to the zone axis) are drawn
    # as they are; with none, their projections; a* right, then c* or b* up
    flat = [k for k, v in enumerate(recip) if abs(_dot(v, nrm)) < 1e-6 * _norm(v)]
    e1 = _unit(recip[flat[0]] if flat else [x - _dot(recip[0], nrm) * n for x, n in zip(recip[0], nrm)])
    e2 = _cross(nrm, e1)
    if len(flat) > 1 and _dot(recip[flat[1]], e2) < 0:
        e2 = [-x for x in e2]
    crystal = dict(_crystal(lat, sym, frac, occ), gmax=gmax, B=bfactor)
    r = numerics("crystal", zone=zone + [offset], **crystal)
    hkl, f2 = _triples(r["hkl"]), list(r["f2"])
    axes = []
    for k, v in enumerate(recip):
        p = [_dot(v, e1), _dot(v, e2)]
        axes.append(p if (k in flat or not flat) and _norm(p) > 1e-6 else [0.0, 0.0])
    imax = max(f2, default=1.0)
    if scale_to == "crystal":
        imax = max(numerics("crystal", strongest=1, **crystal)["strongest"][0], imax)
    g = [_row_times(v, recip) for v in hkl]
    return {"hkl": hkl, "xy": [(_dot(v, e1), _dot(v, e2)) for v in g], "d": [1.0 / v for v in r["g"]],
            "F": [math.sqrt(v) for v in f2], "I": f2,
            "axes": axes, "height": height, "gmax": gmax, "imax": imax}


def layer_spot_radius(i, imax, mode, decades, rmax):
    """Disc radius for an intensity i: the disc area is proportional to I
    (linear), to sqrt(I) (sqrt) or to the log of I over `decades` (log)."""
    q = min(1.0, max(0.0, i / max(imax, 1e-300)))
    if mode == "sqrt":
        q = math.sqrt(q)
    elif mode == "log":
        q = min(1.0, max(0.0, 1 + math.log10(max(q, 1e-300)) / decades))
    return rmax * math.sqrt(q)


def fill_disc(img, cx, cy, rad, color, ring=False):
    inner = (rad - 1.0) ** 2 if ring else -1.0
    for y in range(int(cy) - math.ceil(rad) - 1, int(cy) + math.ceil(rad) + 2):
        dy = (y - cy) ** 2
        if dy > rad ** 2:
            continue
        w = math.sqrt(rad ** 2 - dy)
        x0, x1 = math.ceil(cx - w), math.floor(cx + w) + 1
        if dy >= inner:
            img.fill(x0, x1, y, y + 1, color)
        else:
            for x in range(x0, x1):
                if dy + (x - cx) ** 2 >= inner:
                    img.fill(x, x + 1, y, y + 1, color)


def layer_scale(lay, size):
    """Pixels per 1/Angstrom of the layer picture (the origin is its centre)."""
    ext = max(math.sqrt(max(lay["gmax"] ** 2 - lay["height"] ** 2, 0.0)), 1e-6)
    return (size / 2.0 - 40) / ext


def layer_rmax(lay, size):
    """Radius in pixels of the largest disc: under half the closest spot spacing."""
    spacing = min((_norm(a) for a in lay["axes"] if _norm(a) > 1e-6), default=1.0)
    return max(3.0, min(0.45 * spacing * layer_scale(lay, size), 30.0))


def plot_layer(path, lay, label, mode="log", decades=3.0, show_absent=False,
               size=700, absent_tol=1e-6):
    """Precession-style picture of the layer: a disc per spot, white background,
    the in-plane reciprocal axes labelled, absent spots as open circles."""
    img = Picture(size, size)
    xy, ii = lay["xy"], lay["I"]
    cx = cy = size / 2.0
    scale = layer_scale(lay, size)

    def pos(p):
        return cx + p[0] * scale, cy - p[1] * scale
    imax = lay["imax"]
    rmax = layer_rmax(lay, size)
    for k in sorted(range(len(ii)), key=lambda k: -ii[k]):
        x, y = pos(xy[k])
        if ii[k] < absent_tol * imax:
            if show_absent:
                fill_disc(img, x, y, 3.5, (150, 150, 150), ring=True)
        else:
            fill_disc(img, x, y, max(layer_spot_radius(ii[k], imax, mode, decades, rmax), 1.2), (15, 15, 15))
    ox, oy = (int(v) for v in pos((0, 0)))
    img.fill(ox, ox + 1, oy - 4, oy + 5, (200, 40, 40))
    img.fill(ox - 4, ox + 5, oy, oy + 1, (200, 40, 40))
    col = (20, 60, 170)
    for lab, a in zip("abc", lay["axes"]):
        if _norm(a) < 1e-6:
            continue
        ex, ey = pos(a)
        draw_line(img, ox, oy, int(ex), int(ey), col)
        u = _unit(a)
        for sgn in (1, -1):
            hx, hy = ex - 9 * u[0] + sgn * 4 * u[1], ey + 9 * u[1] + sgn * 4 * u[0]
            draw_line(img, int(ex), int(ey), int(hx), int(hy), col)
        draw_text(img, lab + "*", int(ex + 8 * u[0]) - 6, int(ey - 8 * u[1]) - 7, 2, col)
    draw_text(img, label.upper(), 12, 10, 2, (0, 0, 0))
    img.write(path)


def _zone_from_args(a):
    if a.zone:
        m = re.fullmatch(r"\s*([hkl])\s*=\s*(-?\d+)\s*", a.zone)
        if not m:
            raise ValueError("--zone is h=N, k=N or l=N (hk0 is l=0)")
        return [[1, 0, 0], [0, 1, 0], [0, 0, 1]]["hkl".index(m.group(1))], int(m.group(2))
    if a.normal:
        return [int(v) for v in a.normal], a.offset
    return [0, 0, 1], a.offset


def run_layer(a):
    lat, sym, frac, occ = read_periodic(a.structure, a.ions)
    zone, offset = _zone_from_args(a)
    t0 = time.time()
    lay = layer_reflections(lat, sym, frac, occ, zone, offset, a.resolution,
                            a.wavelength, a.B, a.scale_to)
    ii = lay["I"]
    imax = lay["imax"]
    absent = [v < a.absent_tol * imax for v in ii]
    order = sorted(range(len(ii)), key=lambda k: lay["hkl"][k])
    rows = [("h", "k", "l", "x", "y", "d", "F", "I", "I_rel", "absent")]
    for k in order:
        rows.append(tuple(["%d" % v for v in lay["hkl"][k]] +
                          ["%.5f" % lay["xy"][k][0], "%.5f" % lay["xy"][k][1],
                           "%.5f" % lay["d"][k], "%.5f" % lay["F"][k], "%.5g" % ii[k],
                           "%.5g" % (100.0 * ii[k] / imax), "1" if absent[k] else "0"]))
    label = ("normal %d %d %d layer %d" % (zone[0], zone[1], zone[2], offset))
    if zone in ([0, 0, 1], [1, 0, 0], [0, 1, 0]) and offset == 0:
        label = {"[0, 0, 1]": "hk0", "[1, 0, 0]": "0kl", "[0, 1, 0]": "h0l"}[str(zone)]
    for out in a.out or []:
        ext = os.path.splitext(out)[1].lower()
        if ext == ".png":
            plot_layer(out, lay, label, a.scale, a.decades, a.show_absent, a.size, a.absent_tol)
        elif ext == ".csv":
            with open(out, "w", newline="") as f:
                csv.writer(f).writerows(rows)
        else:
            raise ValueError("--out: unknown extension %r (png, csv)" % ext)
    if a.geometry:
        with open(a.geometry, "w") as f:
            f.write("size %d\nscale %.6f\nrmax %.4f\n" % (a.size, layer_scale(lay, a.size),
                                                       layer_rmax(lay, a.size)))
            for k, v in enumerate(lay["axes"]):
                f.write("ax%dx %.6f\nax%dy %.6f\n" % (k, v[0], k, v[1]))
    info = {"atoms": len(sym), "zone": zone, "offset": offset,
            "resolution": a.resolution, "gmax": lay["gmax"], "height": lay["height"],
            "reflections": len(ii), "absent": sum(absent),
            "axes": lay["axes"],
            "lattice": [[round(v, 6) for v in row] for row in lat],
            "seconds": round(time.time() - t0, 2)}
    if a.json:
        info["table"] = [{"hkl": lay["hkl"][k], "xy": lay["xy"][k], "d": lay["d"][k],
                          "F": lay["F"][k], "I": ii[k],
                          "I_rel": 100.0 * ii[k] / imax, "absent": absent[k]}
                         for k in order]
        print(json.dumps(info))
    else:
        print("%s: %d reflections, %d systematically absent (d ≥ %g Å)" % (
            label, info["reflections"], info["absent"], a.resolution))
        print("%4s %4s %4s %9s %9s %9s %9s %9s %9s %6s" % rows[0])
        for row in rows[1:]:
            print("%4s %4s %4s %9s %9s %9s %9s %9s %9s %6s" % row)
    return 0


# ------------------------------------------------- rotating-crystal frame (#985)

def rotation(axis, deg):
    """Rodrigues rotation matrix about axis by deg degrees."""
    x, y, z = _unit(axis)
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    v = 1 - c
    return [[c + v * x * x, v * x * y - s * z, v * x * z + s * y],
            [v * x * y + s * z, c + v * y * y, v * y * z - s * x],
            [v * x * z - s * y, v * y * z + s * x, c + v * z * z]]


def _quaternion_matrix(q):
    """The rotation of a unit quaternion w, x, y, z."""
    w, x, y, z = q
    return [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]


def orientation_matrix(text):
    """Crystal orientation U (crystal Cartesian -> lab) from 'e1,e2,e3' Euler
    angles in degrees (z, x, z) or 'random:SEED' (uniform in rotation)."""
    if text.startswith("random:"):
        rng = random.Random(int(text[7:]))
        return _quaternion_matrix(_unit([rng.gauss(0, 1) for _ in range(4)]))
    e = [float(t) for t in text.split(",")]
    if len(e) != 3:
        raise ValueError("--orient is 'a,b,c' (Euler angles, degrees) or 'random:SEED'")
    return _times(_times(rotation([0, 0, 1], e[0]), rotation([1, 0, 0], e[1])), rotation([0, 0, 1], e[2]))


def spindle_axis(text):
    """Rotation axis in the lab (x right, y up, z along the beam): x, y, z or
    'a,b,c'; a unit vector."""
    t = text.strip().lower()
    v = {"x": [1, 0, 0], "y": [0, 1, 0], "z": [0, 0, 1]}.get(t)
    if v is None:
        v = [float(p) for p in t.split(",")]
    if len(v) != 3 or not any(v):
        raise ValueError("--axis is x, y, z or 'a,b,c'")
    return _unit(v)


def frame_reflections(lat, sym, frac, occ, wavelength, phi, osc, axis, U, distance,
                      size, bfactor=0.0):
    """Reflections whose reciprocal-lattice point crosses the Ewald sphere while
    the crystal turns from phi to phi + osc degrees about axis.  The beam is +z,
    the detector the plane z = distance with half-width size/2 (mm).  The
    crossing angle comes from g_z(phi) = -lambda |g|^2 / 2, which is
    A cos + B sin = const, solved in closed form (two roots per reflection).
    Returns a list of spots by hkl and phi, each a dict of hkl, x, y (mm), phi,
    tt (deg), d, I (|F|^2 L P exp(-2 B s^2) with L the rotation Lorentz factor
    and P the unpolarised factor), F and absent."""
    half = size / 2.0
    tt_max = math.atan(half * math.sqrt(2.0) / distance)
    r = numerics("crystal", gmax=2 * math.sin(tt_max / 2) / wavelength, B=bfactor, **_crystal(lat, sym, frac, occ))
    to_lab = _times(reciprocal(lat), _transposed(U))
    # Retain extinct reflections for picking, before the relative cutoff.
    faint = 1e-6 * max(max(r["f2"], default=0.0), 1e-300)
    n = axis
    out = []
    for hkl, gl, f2 in zip(_triples(r["hkl"]), r["g"], r["f2"]):
        g0 = _row_times(hkl, to_lab)
        cross = _cross(n, g0)
        # g_z(phi) = A cos(phi) + B sin(phi) + C
        c_ = n[2] * _dot(g0, n)
        a_, b_ = g0[2] - c_, cross[2]
        target = -wavelength * gl ** 2 / 2.0 - c_
        amp = math.hypot(a_, b_)
        if not abs(target) < amp * (1 - 1e-12):
            continue
        for sgn in (1.0, -1.0):
            ph = math.degrees(math.atan2(b_, a_) + sgn * math.acos(target / amp))
            if osc < 360.0 and (ph - phi) % 360.0 > osc:
                continue
            kout = _apply(rotation(n, ph), g0)
            kout[2] += 1.0 / wavelength
            if kout[2] <= 0:
                continue
            x, y = distance * kout[0] / kout[2], distance * kout[1] / kout[2]
            if abs(x) >= half or abs(y) >= half:
                continue
            tt = math.acos(min(1.0, kout[2] * wavelength))
            lor = 1.0 / max(math.sqrt(max(amp ** 2 - target ** 2, 0.0)), 1e-3 * amp)
            pol = (1 + math.cos(tt) ** 2) / 2.0
            out.append({"hkl": hkl, "x": x, "y": y, "phi": ph % 360.0, "tt": math.degrees(tt), "d": 1.0 / gl,
                        "I": f2 * lor * pol, "F": math.sqrt(f2), "absent": f2 < faint})
    out.sort(key=lambda s: (s["hkl"], s["phi"]))
    return out


def frame_image(spots, size, distance, pixels, mosaic=0.0, noise=True,
                seed=1, beamstop=True, gamma=0.8, dark=False):
    """(counts, picture) of the detector, row 0 = top, y up: each reflection as a
    point, blurred (1.5 px detector point spread, plus the mosaic spread seen at
    the detector), on a background that rises toward the beam, with Poisson
    noise and a round beamstop.  Intensities are scaled so the strongest
    spot holds 6e4 counts.  The picture stretches the counts between the 2nd
    percentile and a quarter of the 99.97th, so weak spots show; dark spots on
    light by default."""
    if seed < 0:
        raise ValueError("the seed must not be negative")
    if pixels < 1:
        raise ValueError("the picture needs at least one pixel")
    shown = [s for s in spots if not s["absent"]]
    p = numerics("frame", x=[s["x"] for s in shown], y=[s["y"] for s in shown], I=[s["I"] for s in shown],
                 size=size, distance=distance, pixels=pixels, mosaic=mosaic, noise=noise, seed=seed,
                 beamstop=beamstop, gamma=gamma, dark=dark)
    img = Picture(pixels, pixels)
    img.data[:] = p["rgb"].tobytes()
    return p["counts"], img


def frame_overlays(img, spots, size, distance, wavelength, label=0, rings=None, dark=False):
    """Teaching overlays drawn on the picture only: hkl next to the `label`
    strongest spots and circles at the d values in `rings` (Angstrom) with d and
    2theta."""
    pixels = img.width
    sc = pixels / size
    col_ring = (255, 200, 80) if dark else (200, 60, 60)
    col_txt = (255, 255, 255) if dark else (20, 60, 170)

    def px(x, y):
        return pixels / 2 + x * sc, pixels / 2 - y * sc
    for d in rings or []:
        s = wavelength / (2 * d)
        if s >= 1:
            continue
        tt = 2 * math.asin(s)
        if tt >= math.pi / 2:
            continue
        rad = distance * math.tan(tt)
        n = max(int(2 * math.pi * rad * sc), 16) - 1
        ring = [[round(v) for v in px(rad * math.cos(a), rad * math.sin(a))]
                for a in (2 * math.pi * k / n for k in range(n + 1))]
        for p, q in zip(ring, ring[1:]):
            draw_line(img, *p, *q, col_ring)
        text = "%.2f (%.1f°)" % (d, math.degrees(tt))
        for deg in (50, 130, 20, 160, 80):
            x, y = px(rad * math.cos(math.radians(deg)), rad * math.sin(math.radians(deg)))
            if 4 < x < pixels - text_width(text, 2) - 4 and 14 < y < pixels - 4:
                draw_text(img, text, int(x) + 3, int(y) - 14, 2, col_ring)
                break
    for s in sorted(spots, key=lambda s: -s["I"])[:max(label, 0)]:
        x, y = px(s["x"], s["y"])
        draw_text(img, "%d %d %d" % s["hkl"], int(x) + 7, int(y) - 14, 2, col_txt)


def run_frame(a):
    lat, sym, frac, occ = read_periodic(a.structure, a.ions)
    lam = a.wavelength or DOUBLETS[a.source or "mo"][0]
    if a.wavelength and a.source:
        raise ValueError("give --wavelength or --source, not both")
    axis = spindle_axis(a.axis)
    U = orientation_matrix(a.orient)
    spots = frame_reflections(lat, sym, frac, occ, lam, a.phi, a.osc, axis, U, a.distance,
                              a.size, a.B)
    counts, img = frame_image(spots, a.size, a.distance, a.pixels, a.mosaic, a.noise,
                              a.seed, a.beamstop, a.gamma, a.dark)
    rows = [("h", "k", "l", "x", "y", "phi", "tt", "d", "I", "F", "absent")]
    for s in spots:
        rows.append(tuple(["%d" % v for v in s["hkl"]] +
                          ["%.5f" % s[k] for k in ("x", "y", "phi", "tt", "d")] +
                          ["%.5g" % s["I"], "%.8g" % s["F"], "1" if s["absent"] else "0"]))
    for out in a.out or []:
        ext = os.path.splitext(out)[1].lower()
        if ext == ".png":
            rings = [float(t) for t in a.rings.split(",")] if a.rings else None
            drawn = Picture(img.width, img.height)
            drawn.data[:] = img.data
            frame_overlays(drawn, spots, a.size, a.distance, lam, a.label, rings, a.dark)
            drawn.write(out)
        elif ext == ".npy":
            write_npy(out, counts, a.pixels)
        elif ext == ".csv":
            with open(out, "w", newline="") as f:
                csv.writer(f).writerows(rows)
        else:
            raise ValueError("--out: unknown extension %r (png, npy, csv)" % ext)
    if a.geometry:
        with open(a.geometry, "w") as f:
            f.write("size %d\nscale %.6f\ndistance %.4f\nwavelength %.6f\n" % (
                a.pixels, a.pixels / a.size, a.distance, lam))
    print("frame: %d reflections, φ %g to %g°, wavelength %.5f Å, %d × %d pixels" % (
        len(spots), a.phi, a.phi + a.osc, lam, a.pixels, a.pixels))
    return 0


# ----------------------------------------------------------------------- CLI

def _axis_arg(text):
    if text in ("auto", "selection"):
        return text
    v = [float(p) for p in text.split(",")]
    if len(v) != 3 or not any(v):
        raise argparse.ArgumentTypeError("--axis is auto, selection or 'x,y,z'")
    return v


def run_fibre(a):
    sym, xyz = read_structure(a.structure)
    idx = parse_selection(a.select, len(sym))
    t0 = time.time()
    axis = a.axis
    if axis == "auto":
        axis = None
    elif axis == "selection":
        if len(idx) < 2:
            raise ValueError("--axis selection needs at least two atoms")
        axis = [q - p for p, q in zip(xyz[idx[0]], xyz[idx[-1]])]
    model = Model([sym[i] for i in idx], [xyz[i] for i in idx], axis)
    pat = fibre_pattern(model, a.wavelength, a.distance, a.film_size, a.pixels, a.B,
                        a.length_broadening, a.misalignment, a.tilt, a.map,
                        a.rmax, a.zmax, a.step, a.transform)
    for out in a.out or []:
        ext = os.path.splitext(out)[1].lower()
        if ext == ".png":
            s2 = [r * r + z * z for r, z in zip(pat["R"], pat["Z"])]
            shown = scale_display(pat["I"], s2, a.beamstop, a.scale, a.decades, a.gamma)
            write_png(out, [1 - v for v in shown] if a.invert else shown, a.pixels)
        elif ext == ".npy":
            write_npy(out, pat["I"], a.pixels)
        elif ext == ".csv":
            # One format per image row: csv.writer took a second for 600 x 600.
            with open(out, "w", newline="") as f:
                f.write("x,y,R,Z,I\r\n")
                line = "".join("%.6g,%%.6g,%%.6g,%%.6g,%%.6g\r\n" % x for x in pat["x"])
                for k, y in enumerate(pat["y"]):
                    row = slice(k * a.pixels, (k + 1) * a.pixels)
                    f.write(line % tuple(_flat(zip([y] * a.pixels, pat["R"][row], pat["Z"][row], pat["I"][row]))))
        else:
            raise ValueError("--out: unknown extension %r (png, npy, csv)" % ext)
    info = {"atoms": len(idx), "axis": [round(v, 6) for v in model.axis],
            "map": a.map, "pixels": a.pixels, "wavelength": a.wavelength,
            "distance_mm": a.distance, "film_mm": a.film_size,
            "max_intensity": max(pat["I"]), "seconds": round(time.time() - t0, 2)}
    helix = pat["helix"]
    info["transform"] = "helical" if helix else "finite"
    if helix:
        info["helix"] = {k: v for k, v in helix.items() if k != "motif"}
        info["axis"] = helix["axis"]
    if a.geometry:
        with open(a.geometry, "w") as f:
            f.write("repeat %.8g\n" % (helix["repeat"] if helix else 0))
    if a.json:
        print(json.dumps(info))
    else:
        print("%s transform%s" % (info["transform"],
              "; repeat %.3f A, %d units / %d turns" %
              (helix["repeat"], helix["units"], helix["turns"]) if helix else ""))
        print("%d atoms, axis %s, %dx%d %s map in %.1f s" % (
            info["atoms"], info["axis"], a.pixels, a.pixels, a.map, info["seconds"]))
    return 0


def build_parser():
    p = argparse.ArgumentParser(prog="ecce-xrd", description=__doc__.splitlines()[0])
    sub = p.add_subparsers(dest="command", required=True)
    f = sub.add_parser("fibre", help="fibre diffraction pattern")
    f.add_argument("structure")
    f.add_argument("--select", default="", help="atom numbers from 1, e.g. 1-40,57")
    f.add_argument("--axis", type=_axis_arg, default=None, help="auto (principal axis), selection (first to last selected atom) or x,y,z")
    f.add_argument("--transform", choices=("auto", "helical", "finite"), default="auto",
                   help="auto: fit a helical repeat, otherwise finite-model sum")
    f.add_argument("--geometry", help="write inferred repeat for the window")
    f.add_argument("--wavelength", type=float, default=1.5418, help="Angstrom (Cu Ka)")
    f.add_argument("--distance", type=float, default=30.0, help="sample-film, mm")
    f.add_argument("--film-size", type=float, default=40.0, help="film edge, mm")
    f.add_argument("--pixels", type=int, default=400)
    f.add_argument("--rmax", type=float, help="rz map: R range, 1/Angstrom")
    f.add_argument("--zmax", type=float, help="rz map: Z range, 1/Angstrom")
    f.add_argument("--step", type=float, default=0.005, help="(R,Z) grid step, 1/Angstrom")
    f.add_argument("--B", type=float, default=20.0, help="isotropic B, Angstrom^2")
    f.add_argument("--length-broadening", type=float, default=100.0,
                   help="effective fibre length, Angstrom (0 = off)")
    f.add_argument("--misalignment", type=float, default=8.0, help="axis spread, degrees")
    f.add_argument("--tilt", type=float, default=0.0, help="fibre tilt out of the film plane, degrees")
    f.add_argument("--map", choices=("film", "rz"), default="film")
    f.add_argument("--scale", choices=("log", "sqrt", "linear"), default="log")
    f.add_argument("--decades", type=float, default=2.5, help="log scale range")
    f.add_argument("--gamma", type=float, default=1.0)
    f.add_argument("--beamstop", type=float, default=0.012, help="masked |S| for scaling, 1/Angstrom")
    f.add_argument("--invert", action=argparse.BooleanOptionalAction, default=True,
                   help="dark spots on white (default); --no-invert for light on dark")
    f.add_argument("--out", action="append", help=".png, .npy or .csv (repeatable)")
    f.add_argument("--json", action="store_true")
    f.set_defaults(func=run_fibre)

    q = sub.add_parser("powder", help="powder diffraction pattern of a periodic structure")
    q.add_argument("structure", help=".cif, or .xyz/.mvm/.pdb with a lattice")
    q.add_argument("--wavelength", type=float, default=CU_KA1, help="Angstrom (Cu Ka1)")
    q.add_argument("--source", choices=sorted(DOUBLETS),
                   help="Cu, Mo or Co tube: with the doublet, Ka1 and Ka2 lines from the tabulated wavelengths")
    q.add_argument("--doublet", action=argparse.BooleanOptionalAction, default=None,
                   help="Ka1/Ka2 doublet, Ka2 at half the intensity (default on with --source)")
    q.add_argument("--tt-min", type=float, default=5.0, help="first 2theta, degrees")
    q.add_argument("--tt-max", type=float, default=90.0, help="last 2theta, degrees")
    q.add_argument("--fwhm", type=float, default=0.1, help="peak width, degrees 2theta")
    q.add_argument("--eta", type=float, default=0.5, help="pseudo-Voigt mixing, 0 Gauss .. 1 Lorentz")
    q.add_argument("--keep-area", action="store_true",
                   help="peaks keep their area when --fwhm/--eta change (a wider peak is lower)")
    q.add_argument("--B", type=float, default=0.0, help="isotropic B, Angstrom^2")
    q.add_argument("--pref", default="", help="preferred-orientation direction h,k,l (March-Dollase); empty = none")
    q.add_argument("--pref-r", type=float, default=1.0, help="March-Dollase strength r: 1 none, <1 plates, >1 needles")
    q.add_argument("--slit", choices=("none", "fixed", "auto"), default="none",
                   help="divergence slit: fixed (beam overflows the sample at low angle) or automatic")
    q.add_argument("--sample-length", type=float, default=20.0, help="sample length along the beam, mm")
    q.add_argument("--radius", type=float, default=240.0, help="goniometer radius, mm")
    q.add_argument("--slit-angle", type=float, default=0.5, help="fixed divergence slit angle, degrees")
    q.add_argument("--ions", default="none", help="none (neutral atoms), auto (charges written in the file) or typed charges such as K=1,Cl=-1")
    q.add_argument("--step", type=float, default=0.01, help="2theta grid, degrees")
    q.add_argument("--dtol", type=float, default=1e-4, help="reflections closer in d than this (A) are merged")
    q.add_argument("--min-intensity", type=float, default=1e-3,
                   help="reflections below this I_rel are left out of the table")
    q.add_argument("--measured", help="two columns 2theta, intensity: drawn as a second curve")
    q.add_argument("--table", help="reflection table as .csv")
    q.add_argument("--out", action="append", help=".png or .csv pattern (repeatable)")
    q.add_argument("--json", action="store_true")
    q.set_defaults(func=run_powder)

    r = sub.add_parser("reflection", help="one reflection step by step: Bragg's law and the structure factor")
    r.add_argument("structure", help=".cif, or .xyz/.mvm/.pdb with a lattice")
    r.add_argument("hkl", type=int, nargs=3, metavar=("H", "K", "L"))
    r.add_argument("--wavelength", type=float, default=CU_KA1, help="Angstrom (Cu Ka1)")
    r.add_argument("--source", choices=sorted(DOUBLETS), help="Ka1 of a Cu, Mo or Co tube")
    r.add_argument("--B", type=float, default=0.0, help="isotropic B, Angstrom^2")
    r.add_argument("--ions", default="none", help="none (neutral atoms), auto (charges written in the file) or typed charges such as K=1,Cl=-1")
    r.add_argument("--dtol", type=float, default=1e-4, help="reflections closer in d than this (A) are one line")
    r.add_argument("--out", help="write the text (or JSON) to this file instead")
    r.add_argument("--json", action="store_true")
    r.set_defaults(func=run_reflection)

    fa = sub.add_parser("factors", help="atomic or ionic form factor f and the Lorentz-polarisation factors against 2theta")
    fa.add_argument("structure", nargs="?", help="take the species from this structure (with --ions) when --species is empty")
    fa.add_argument("--ions", default="none", help="none, auto or typed charges such as K=1,Cl=-1, for the species of the structure")
    fa.add_argument("--species", default="", help="elements or ions, e.g. Na+,Cl-,O2-,Fe (default: those of the structure, else Na+,Cl-)")
    fa.add_argument("--wavelength", type=float, default=CU_KA1, help="Angstrom (Cu Ka1)")
    fa.add_argument("--source", choices=sorted(DOUBLETS), help="use the Ka1 wavelength of cu, mo or co")
    fa.add_argument("--tt-min", type=float, default=5.0, help="degrees 2theta")
    fa.add_argument("--tt-max", type=float, default=150.0, help="degrees 2theta")
    fa.add_argument("--step", type=float, default=5.0, help="degrees 2theta")
    fa.add_argument("--out", action="append", help="write the table to a .csv instead of the screen (may be repeated)")
    fa.add_argument("--json", action="store_true")
    fa.set_defaults(func=run_factors)
    d = sub.add_parser("debye", help="molecule or cell contents: orientationally averaged Debye scattering")
    d.add_argument("structure", help=".xyz, .mvm, .pdb or .cif (cell contents)")
    d.add_argument("--select", default="", help="atom numbers from 1, e.g. 1-40,57")
    d.add_argument("--wavelength", type=float, default=CU_KA1, help="Angstrom (Cu Ka1)")
    d.add_argument("--source", choices=sorted(DOUBLETS), help="Cu, Mo or Co tabulated wavelengths")
    d.add_argument("--doublet", action=argparse.BooleanOptionalAction, default=None,
                   help="Ka1/Ka2 mixture, ratio 2:1 (default on with --source)")
    d.add_argument("--tt-min", type=float, default=5.0, help="first 2theta, degrees")
    d.add_argument("--tt-max", type=float, default=90.0, help="last 2theta, degrees")
    d.add_argument("--step", type=float, default=0.01, help="2theta grid, degrees")
    d.add_argument("--B", type=float, default=0.0, help="isotropic B, Angstrom^2")
    d.add_argument("--measured", help="measured pattern as a second curve, as for powder")
    d.add_argument("--out", action="append", help=".png or .csv pattern (repeatable)")
    d.add_argument("--json", action="store_true", help="method metadata and sampled curves")
    d.set_defaults(func=run_debye)

    y = sub.add_parser("layer", help="single-crystal reciprocal-lattice layer (precession style)")
    y.add_argument("--ions", default="none", help="none (neutral atoms), auto (charges written in the file) or typed charges such as K=1,Cl=-1")
    y.add_argument("structure", help=".cif, or .xyz/.mvm/.pdb with a lattice")
    g = y.add_mutually_exclusive_group()
    g.add_argument("--zone", help="h=N, k=N or l=N: hk0 is l=0, h0l is k=0, 0kl is h=0")
    g.add_argument("--normal", type=int, nargs=3, metavar=("U", "V", "W"),
                   help="zone axis [uvw]: the layer holds the hkl with uh+vk+wl = --offset")
    y.add_argument("--offset", type=int, default=0, help="layer number with --normal (default 0)")
    y.add_argument("--resolution", type=float, default=1.0, help="d_min, Angstrom")
    y.add_argument("--wavelength", type=float, help="also limit 1/d to the Ewald limit 2/lambda")
    y.add_argument("--B", type=float, default=0.0, help="isotropic B, Angstrom^2")
    y.add_argument("--scale", choices=("log", "sqrt", "linear"), default="log",
                   help="disc area against |F|^2")
    y.add_argument("--decades", type=float, default=3.0, help="log scale range")
    y.add_argument("--scale-to", choices=("crystal", "layer"), default="crystal",
                   help="I_rel = 100 for the strongest reflection of the whole crystal (default) or of this layer")
    y.add_argument("--show-absent", action="store_true", help="open circles for absent spots")
    y.add_argument("--absent-tol", type=float, default=1e-6,
                   help="spots below this fraction of the strongest |F|^2 are absent")
    y.add_argument("--size", type=int, default=700, help="PNG edge, pixels")
    y.add_argument("--geometry", help="write the PNG's pixel scale (size, scale) to this file")
    y.add_argument("--out", action="append", help=".png or .csv (repeatable)")
    y.add_argument("--json", action="store_true")
    y.set_defaults(func=run_layer)

    r = sub.add_parser("frame", help="detector frame of a rotating single crystal")
    r.add_argument("--ions", default="none", help="none (neutral atoms), auto (charges written in the file) or typed charges such as K=1,Cl=-1")
    r.add_argument("structure", help=".cif, or .xyz/.mvm/.pdb with a lattice")
    r.add_argument("--wavelength", type=float, help="Angstrom (default Mo Ka1)")
    r.add_argument("--source", choices=sorted(DOUBLETS), help="Cu, Mo or Co Ka1 wavelength")
    r.add_argument("--phi", type=float, default=0.0, help="start angle, degrees")
    r.add_argument("--osc", type=float, default=10.0, help="oscillation range, degrees (360 = full turn)")
    r.add_argument("--axis", default="y", help="rotation axis in the lab: x, y (vertical), z or 'a,b,c'")
    r.add_argument("--orient", default="23,17,11",
                   help="crystal orientation: Euler angles 'a,b,c' (degrees) or random:SEED "
                   "(the same seed gives the same orientation; ECCE before 9.8 gave another one)")
    r.add_argument("--distance", type=float, default=90.0, help="crystal to detector, mm")
    r.add_argument("--size", type=float, default=150.0, help="detector edge, mm")
    r.add_argument("--pixels", type=int, default=1000, help="image edge, pixels")
    r.add_argument("--B", type=float, default=1.5, help="isotropic B, Angstrom^2")
    r.add_argument("--mosaic", type=float, default=0.2, help="mosaic spread, degrees")
    r.add_argument("--noise", action=argparse.BooleanOptionalAction, default=True,
                   help="Poisson counting noise")
    r.add_argument("--seed", type=int, default=1,
                   help="noise seed: the same seed gives the same noise (ECCE before 9.8 gave other noise)")
    r.add_argument("--beamstop", action=argparse.BooleanOptionalAction, default=True)
    r.add_argument("--gamma", type=float, default=0.8, help="display gamma (below 1 lifts weak spots)")
    r.add_argument("--dark", action="store_true", help="false colour on dark instead of dark spots on light")
    r.add_argument("--label", type=int, default=0, metavar="N", help="overlay: hkl at the N strongest spots")
    r.add_argument("--rings", nargs="?", const="3.0,2.0,1.5,1.0",
                   help="overlay: resolution rings at these d, Angstrom (default 3.0,2.0,1.5,1.0)")
    r.add_argument("--geometry", help="write the PNG's pixel scale (size, scale in pixels/mm) to this file")
    r.add_argument("--out", action="append", help=".png, .npy (counts) or .csv (reflections)")
    r.set_defaults(func=run_frame)
    return p


def main(argv=None):
    # The Diffraction window reads this output as UTF-8 (Å, φ, θ); a Windows
    # pipe would otherwise use the ANSI code page, which has no φ.
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except (AttributeError, ValueError):
        pass
    a = build_parser().parse_args(argv)
    try:
        return a.func(a)
    except (OSError, ValueError) as e:
        print("error: %s" % e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
