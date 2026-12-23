#!/usr/bin/env python3
"""ecce-xrd: calculated X-ray diffraction patterns (#971).

    ecce-xrd fibre STRUCTURE [options]     fibre pattern: molecules aligned on
                                           one axis, randomly rotated about it
    ecce-xrd debye STRUCTURE [options]     Debye scattering of molecule/cell contents
    ecce-xrd powder STRUCTURE [options]    powder pattern of a periodic structure
    ecce-xrd reflection STRUCTURE H K L    one reflection worked out step by step

The structure is an .xyz, .pdb or .mvm file; --select takes atom numbers from
1 ("1-40,57").  numpy only (no scipy, no wx).  Powder takes a .cif, an .mvm
with lattice_vectors or an .xyz whose comment line has Lattice="ax ay az bx by
bz cx cy cz" (extended xyz, as the Builder writes it).      ecce-xrd layer STRUCTURE --zone l=0      reciprocal-lattice layer (hk0, h0l, 0kl)
of a periodic structure, spots sized by |F|^2 (#972).

Units: reciprocal space is S = 1/d in 1/Angstrom, with R the component
perpendicular to the fibre axis and Z the component along it.  A flat film
perpendicular to the beam, the fibre axis in the film plane perpendicular to
the beam (optionally tilted), maps a film point to (R, Z) through the Ewald
sphere; no iteration is needed.
"""
import argparse
import csv
from fractions import Fraction
import json
import math
import os
import re
import struct
import sys
import time
import zlib

import numpy as np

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


def form_factor(symbol, s):
    """Atomic form factor at s = sin(theta)/lambda = 1/(2d), s an array."""
    try:
        a, b, c = _FF[symbol]
    except KeyError:
        raise ValueError("no form factor for element %r (have %s)"
                         % (symbol, " ".join(sorted(_FF))))
    s2 = np.asarray(s, dtype=float) ** 2
    return sum(ai * np.exp(-bi * s2) for ai, bi in zip(a, b)) + c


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
    return sym, np.array(xyz, dtype=float)


def parse_selection(text, natoms):
    """'1-40,57' -> zero-based index array; empty text selects everything."""
    if not text:
        return np.arange(natoms)
    idx = []
    for part in text.replace(" ", "").split(","):
        if not part:
            continue
        a, _, b = part.partition("-")
        lo, hi = int(a), int(b or a)
        if lo < 1 or hi > natoms or hi < lo:
            raise ValueError("selection %r is outside 1-%d" % (part, natoms))
        idx.extend(range(lo - 1, hi))
    return np.array(sorted(set(idx)))


def fibre_axis(xyz):
    """Principal axis of the atoms with the largest spread (the helix axis)."""
    c = xyz - xyz.mean(axis=0)
    w, v = np.linalg.eigh(c.T @ c)
    return v[:, np.argmax(w)]


class Model:
    """Atoms in cylindrical coordinates about the fibre axis."""

    def __init__(self, symbols, xyz, axis=None):
        xyz = np.asarray(xyz, dtype=float)
        ax = fibre_axis(xyz) if axis is None else np.asarray(axis, float)
        ax = ax / np.linalg.norm(ax)
        c = xyz - xyz.mean(axis=0)
        helper = np.array([1.0, 0, 0]) if abs(ax[0]) < 0.9 else np.array([0, 1.0, 0])
        e1 = np.cross(ax, helper)
        e1 /= np.linalg.norm(e1)
        e2 = np.cross(ax, e1)
        self.explicit_axis = axis is not None
        self.xyz = xyz
        self.axis = ax
        self.z = c @ ax
        x, y = c @ e1, c @ e2
        self.r = np.hypot(x, y)
        self.phi = np.arctan2(y, x)
        self.symbols = list(symbols)
        self.elements = sorted(set(symbols))
        self.groups = [np.array([i for i, s in enumerate(symbols) if s == e])
                       for e in self.elements]
        for e in self.elements:
            form_factor(e, 0.0)


# ------------------------------------------------------------- calculation

def bessel_table(x, nmax):
    """J_n(x) for n = -nmax..nmax as an array [len(x), 2*nmax+1] (columns in
    order n = 0..nmax, -nmax..-1, as numpy's FFT lays them out).

    exp(i x sin t) = sum_n J_n(x) exp(i n t), so J_n is the FFT of the
    integrand over one period; the trapezoid rule on a periodic integrand is
    exact up to J_{n+K}, which is negligible for K well beyond n + x.
    """
    x = np.asarray(x, dtype=float)
    need = 2 * (nmax + float(np.max(np.abs(x))) + 16)
    k = min(m << max(0, math.ceil(math.log2(need / m))) for m in (4, 12, 20))
    # The integrand is even about t = pi/2 and conjugate under t -> -t: a
    # quarter of the period gives the rest, and its transform is real.
    arg = x[:, None] * np.sin(2 * np.pi * np.arange(k // 4 + 1) / k)[None, :]
    half = np.empty((len(x), k // 2 + 1), complex)
    half[:, :k // 4 + 1].real = np.cos(arg)
    half[:, :k // 4 + 1].imag = np.sin(arg)
    half[:, k // 4 + 1:] = half[:, k // 4 - 1::-1]
    spec = np.fft.hfft(half, k, axis=1)
    return np.concatenate([spec[:, :nmax + 1], spec[:, k - nmax:]], axis=1) / k


def _orders(xmax):
    return int(math.ceil(xmax + 4 * xmax ** (1 / 3.0) + 12))


def intensity_rz(model, rs, zs, bfactor=0.0):
    """Cylindrically averaged |F|^2 on the grid rs x zs (1/Angstrom), shape
    [len(rs), len(zs)]:  I = sum_n |sum_j f_j J_n(2 pi R r_j) e^{-i n phi_j}
    e^{2 pi i Z z_j}|^2.  The form factor depends on |S| = sqrt(R^2 + Z^2)."""
    rs, zs = np.asarray(rs, float), np.asarray(zs, float)
    # With g_n = sum_j f J_n e^{-i n phi} (c + i s) and J_-n = (-1)^n J_n, the
    # orders n and -n together are twice the sum of four real squares.
    arg = 2 * np.pi * zs[:, None] * model.z[None, :]
    trig_z = np.cos(arg), np.sin(arg)
    out = np.empty((len(rs), len(zs)))
    rmax = float(model.r.max()) if len(model.r) else 0.0
    top = _orders(2 * np.pi * float(np.max(np.abs(rs))) * rmax) if len(rs) else 0
    arg = model.phi[:, None] * np.arange(top + 1)[None, :]
    trig_n = np.cos(arg), np.sin(arg)
    for ir, rr in enumerate(rs):
        n = _orders(2 * np.pi * rr * rmax)
        jn = bessel_table(2 * np.pi * rr * model.r, n)[:, :n + 1]
        jn[:, 1:] *= math.sqrt(2)
        s = 0.5 * np.hypot(rr, zs)
        damp = np.exp(-bfactor * s * s / 2.0)
        parts = [(idx, (form_factor(el, s) * damp)[:, None])
                 for el, idx in zip(model.elements, model.groups)]
        total = np.zeros(len(zs))
        for tn in trig_n:
            a = jn * tn[:, :n + 1]
            for tz in trig_z:
                g = sum(f * (tz[:, idx] @ a[idx]) for idx, f in parts)
                total += np.einsum("ij,ij->i", g, g)
        out[ir] = total
    return out


def helical_repeat(model):
    """Fit a screw to consecutive P or peptide N anchors in file order.

    Reject short, bent or irregular chains rather than inventing a repeat.
    The rational approximation closes the measured screw into an axial cell.
    """
    for element, cutoff in (("P", 9.0), ("N", 4.0)):
        anchors = model.xyz[np.array(model.symbols) == element]
        if len(anchors) < 6:
            continue
        breaks = np.flatnonzero(np.linalg.norm(np.diff(anchors, axis=0), axis=1) > cutoff) + 1
        chain = max(np.split(anchors, breaks), key=len)
        if len(chain) < 6:
            continue
        a, b = chain[:-1], chain[1:]
        ac, bc = a.mean(axis=0), b.mean(axis=0)
        u, _, vt = np.linalg.svd((a - ac).T @ (b - bc))
        rot = vt.T @ np.diag([1, 1, np.linalg.det(vt.T @ u.T)]) @ u.T
        shift = bc - rot @ ac
        error = float(np.sqrt(np.mean(np.sum((a @ rot.T + shift - b) ** 2, axis=1))))
        if error > 0.15:
            continue
        w, v = np.linalg.eig(rot)
        axis = v[:, np.argmin(abs(w - 1))].real
        axis /= np.linalg.norm(axis)
        rise = float(shift @ axis)
        if rise < 0:
            axis, rise = -axis, -rise
        if model.explicit_axis and abs(float(axis @ model.axis)) < 0.999:
            continue
        angle = math.atan2(float(axis @ np.array([rot[2, 1] - rot[1, 2],
                                                 rot[0, 2] - rot[2, 0],
                                                 rot[1, 0] - rot[0, 1]])) / 2,
                           (np.trace(rot) - 1) / 2)
        turns = Fraction(angle / (2 * math.pi)).limit_denominator(20)
        if (rise < 0.5 or abs(angle) < 0.2 or turns.numerator == 0 or
                abs(float(turns) * 2 * math.pi - angle) > math.radians(1)):
            continue
        origin = np.linalg.lstsq(np.eye(3) - rot + np.outer(axis, axis),
                                 shift - rise * axis, rcond=None)[0]
        # Keep complete interior steps, then fold them onto one screw unit.
        # Averaging equivalent units removes end caps and small model deviations.
        xyz = model.xyz - origin
        z = xyz @ axis
        lo = math.ceil(float(z.min()) / rise) + 1
        hi = math.floor(float(z.max()) / rise) - 1
        if hi - lo < 3:
            continue
        keep = (z >= lo * rise) & (z < hi * rise)
        xyz, z = xyz[keep], z[keep]
        k = np.floor(z / rise)
        theta = -k * float(turns) * 2 * math.pi
        radial = xyz - z[:, None] * axis
        folded = (radial * np.cos(theta)[:, None] +
                  np.cross(axis, radial) * np.sin(theta)[:, None] +
                  (z - k * rise)[:, None] * axis)
        motif = Model(list(np.array(model.symbols)[keep]), folded, axis)
        # Model centres coordinates for finite objects; a helix must use its screw axis.
        helper = np.array([1., 0, 0]) if abs(axis[0]) < 0.9 else np.array([0., 1, 0])
        e1 = np.cross(axis, helper)
        e1 /= np.linalg.norm(e1)
        e2 = np.cross(axis, e1)
        motif.z = folded @ axis
        motif.r = np.hypot(folded @ e1, folded @ e2)
        motif.phi = np.arctan2(folded @ e2, folded @ e1)
        return {"motif": motif, "rise": rise, "units": turns.denominator,
                "turns": turns.numerator, "repeat": rise * turns.denominator,
                "weight": turns.denominator / (hi - lo), "fit_rmsd": error,
                "anchor": element, "axis": axis.tolist()}
    raise ValueError("no regular helical backbone found; use --transform finite for non-helical fibres")


def helical_lines(helix, rs, layers, bfactor=0.0):
    """Line weights: sum over n with l - n*t divisible by u, Z = l/c."""
    m = helix["motif"]
    rs, layers = np.asarray(rs, float), np.asarray(layers, int)
    zs = layers / helix["repeat"]
    out = np.zeros((len(rs), len(layers)))
    if not len(rs):
        return out
    ez = np.exp(2j * np.pi * zs[:, None] * m.z)
    radius = float(m.r.max())
    top = _orders(2 * np.pi * float(np.max(np.abs(rs))) * radius)
    phase = np.exp(-1j * np.arange(-top, top + 1)[None, :] * m.phi[:, None])
    # Layers of one residue l mod u share their allowed orders; only those are
    # summed, 1/u of all.
    units = helix["units"]
    classes = [(k, [ez[np.ix_(k, idx)] for idx in m.groups])
               for k in (np.flatnonzero(layers % units == c) for c in range(units)) if len(k)]
    for ir, rr in enumerate(rs):
        nmax = _orders(2 * np.pi * rr * radius)
        ns = np.concatenate([np.arange(nmax + 1), np.arange(-nmax, 0)])
        jn = bessel_table(2 * np.pi * rr * m.r, nmax)
        s = 0.5 * np.hypot(rr, zs)
        damp = np.exp(-bfactor * s * s / 2)
        fs = [form_factor(el, s) * damp for el in m.elements]
        for k, ezk in classes:
            cols = np.flatnonzero((layers[k[0]] - helix["turns"] * ns) % units == 0)
            a = jn[:, cols] * phase[:, ns[cols] + top]
            amp = sum(f[k, None] * (e @ a[idx]) for f, e, idx in zip(fs, ezk, m.groups))
            out[ir, k] = np.sum(amp.real ** 2 + amp.imag ** 2, axis=1) * helix["weight"] ** 2
    return out


def helical_grid(helix, rs, zs, bfactor=0.0, length=100.0):
    """Broaden delta layer lines with a normalized Gaussian; no shape fringes."""
    zs = np.asarray(zs, float)
    step = float(zs[1] - zs[0])
    sigma = 1 / (2.354820045 * length) if length > 0 else 0.0
    top = int(math.ceil((zs[-1] + 5 * sigma) * helix["repeat"]))
    layers = np.arange(top + 1)
    weights = helical_lines(helix, rs, layers, bfactor)
    grid = np.zeros((len(rs), len(zs)))
    for i, zline in enumerate(layers / helix["repeat"]):
        if sigma == 0:
            # Deposit a delta with conserved area even between grid points.
            q = zline / step
            j = int(math.floor(q))
            for col, fraction in ((j, 1 - (q - j)), (j + 1, q - j)):
                if col < len(zs):
                    grid[:, col] += weights[:, i] * fraction / step
        else:
            profile = np.exp(-0.5 * ((zs - zline) / sigma) ** 2)
            if i:
                profile += np.exp(-0.5 * ((zs + zline) / sigma) ** 2)
            grid += weights[:, i, None] * profile / (math.sqrt(2 * math.pi) * sigma)
    return grid


def intensity_rz_bruteforce(model, rs, zs, nangles=720, bfactor=0.0):
    """The same average done directly: |F(S)|^2 of the atoms for S at
    nangles azimuths about the axis, averaged.  No Bessel functions."""
    out = np.zeros((len(rs), len(zs)))
    psi = 2 * np.pi * np.arange(nangles) / nangles
    x, y = model.r * np.cos(model.phi), model.r * np.sin(model.phi)
    for ir, rr in enumerate(rs):
        for iz, zz in enumerate(zs):
            s = 0.5 * math.hypot(rr, zz)
            ph = 2 * np.pi * (rr * (np.cos(psi)[:, None] * x[None, :] +
                                    np.sin(psi)[:, None] * y[None, :]) +
                              zz * model.z[None, :])
            e = np.exp(1j * ph)
            f = np.zeros(len(x))
            for el, idx in zip(model.elements, model.groups):
                f[idx] = form_factor(el, s) * math.exp(-bfactor * s * s / 2.0)
            out[ir, iz] = np.mean(np.abs(e @ f) ** 2)
    return out


def length_broaden(grid, h, length):
    """Gaussian smear along Z (axis 1; the grid starts at Z = 0) for an
    effective fibre length `length` Angstrom: FWHM = 1/length."""
    sigma = 1.0 / (2.3548 * length) / h
    half = int(math.ceil(4 * sigma))
    if half < 1:
        return grid
    k = np.exp(-0.5 * (np.arange(-half, half + 1) / sigma) ** 2)
    k /= k.sum()
    pad = np.pad(grid, ((0, 0), (half, half)), mode="reflect")
    return sum(k[i] * pad[:, i:i + grid.shape[1]] for i in range(len(k)))


class Grid:
    """I(R, Z) on R, Z >= 0 with spacing h, evaluated by bilinear lookup."""

    def __init__(self, data, h):
        self.data, self.h = data, h

    def at(self, r, z):
        fr = np.clip(np.abs(r) / self.h, 0, self.data.shape[0] - 1.000001)
        fz = np.clip(np.abs(z) / self.h, 0, self.data.shape[1] - 1.000001)
        i, j = fr.astype(int), fz.astype(int)
        u, v = fr - i, fz - j
        d = self.data
        return ((1 - u) * (1 - v) * d[i, j] + u * (1 - v) * d[i + 1, j] +
                (1 - u) * v * d[i, j + 1] + u * v * d[i + 1, j + 1])

    def smeared(self, r, z, angles, weights, chunk=8192):
        """sum_k weights[k] * at((r, z) turned by angles[k]) for flat r, z.

        Runs in blocks that stay in the cache, with the arrays reused: this
        loop over points x angles is nearly the whole cost of a small model."""
        nr, nz = self.data.shape
        d = self.data
        # The bilinear form d00 + u dr + v (dz + u drz), one record per cell.
        dr, dz = np.zeros_like(d), np.zeros_like(d)
        dr[:-1] = d[1:] - d[:-1]
        dz[:, :-1] = d[:, 1:] - d[:, :-1]
        drz = np.zeros_like(d)
        drz[:-1] = dz[1:] - dz[:-1]
        tables = [t.ravel() for t in (drz, dz, dr, d)]
        out = np.zeros(len(r))
        turns = [(math.cos(t) / self.h, math.sin(t) / self.h, w)
                 for t, w in zip(angles, weights)]
        for lo in range(0, len(r), chunk):
            rc, zc = r[lo:lo + chunk], z[lo:lo + chunk]
            u, v, t, acc = (np.empty(len(rc)) for _ in range(4))
            i, j = np.empty(len(rc), np.intp), np.empty(len(rc), np.intp)
            total = out[lo:lo + chunk]
            for c, s, w in turns:
                for q, a, b, qa, qb, idx, n in ((u, rc, zc, c, s, i, nr), (v, zc, rc, c, -s, j, nz)):
                    np.multiply(a, qa, out=q)
                    np.multiply(b, qb, out=t)
                    q += t
                    np.abs(q, out=q)
                    np.minimum(q, n - 1.000001, out=q)
                    np.copyto(idx, q, casting="unsafe")
                    q -= idx
                i *= nz
                i += j
                np.take(tables[0], i, out=acc, mode="clip")
                acc *= u
                acc += np.take(tables[1], i, out=t, mode="clip")
                acc *= v
                np.take(tables[2], i, out=t, mode="clip")
                t *= u
                acc += t
                acc += np.take(tables[3], i, out=t, mode="clip")
                acc *= w
                total += acc
        return out


def film_coordinates(nx, ny, size_x, size_y, distance, wavelength, tilt=0.0):
    """x, y (mm, y up), and (R, Z) for every film pixel.  Lab axes: x along
    the equator, b along the beam, y along the (untilted) fibre."""
    xs = (np.arange(nx) + 0.5) / nx * size_x - size_x / 2
    ys = size_y / 2 - (np.arange(ny) + 0.5) / ny * size_y
    x, y = np.meshgrid(xs, ys)
    rho = np.sqrt(x * x + y * y + distance * distance)
    sx, sb, sy = x / rho / wavelength, (distance / rho - 1) / wavelength, y / rho / wavelength
    t = math.radians(tilt)
    z = sb * math.sin(t) + sy * math.cos(t)
    s2 = sx * sx + sb * sb + sy * sy
    return x, y, np.sqrt(np.maximum(s2 - z * z, 0.0)), z


def scale_display(i, smin, beamstop, mode, decades, gamma):
    """Intensities to 0..1 for display.  The centre (|S| < beamstop) is
    masked first: it holds the (sum of f)^2 peak and would set the scale."""
    s = np.sqrt(smin)
    keep = s >= beamstop
    ref = np.percentile(i[keep], 99.9) if keep.any() else i.max()
    v = np.where(keep, i / max(ref, 1e-300), 0.0)
    if mode == "log":
        v = np.clip(1 + np.log10(np.maximum(v, 1e-300)) / decades, 0, 1)
    elif mode == "sqrt":
        v = np.sqrt(np.clip(v, 0, 1))
    else:
        v = np.clip(v, 0, 1)
    return v ** gamma


def write_png(path, gray):
    """8-bit greyscale PNG of an array in 0..1 (zlib only, no imaging library)."""
    g = np.round(np.clip(gray, 0, 1) * 255).astype(np.uint8)
    raw = b"".join(b"\x00" + row.tobytes() for row in g)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" +
                chunk(b"IHDR", struct.pack(">IIBBBBB", g.shape[1], g.shape[0], 8, 0, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


# --------------------------------------------------------------------- fibre

def fibre_pattern(model, wavelength=1.5418, distance=30.0, film=40.0, pixels=400,
                  bfactor=20.0, length=100.0, misalignment=8.0, tilt=0.0,
                  map_kind="film", rmax=None, zmax=None, step=0.005, transform="auto"):
    """The pattern as a dict: x, y (axes of the image), R, Z, I, all [ny, nx]."""
    if map_kind == "film":
        x, y, r, z = film_coordinates(pixels, pixels, film, film, distance,
                                      wavelength, tilt)
        smax = float(np.sqrt(r * r + z * z).max())
        if misalignment <= 0:
            rg, zg = float(np.abs(r).max()), float(np.abs(z).max())
        else:
            rg = zg = smax
    else:
        rg, zg = rmax or 0.5, zmax or 0.5
        xs = np.linspace(-rg, rg, pixels)
        ys = np.linspace(zg, -zg, pixels)
        x, y = np.meshgrid(xs, ys)
        r, z = np.abs(x), y
    helix = None
    if transform != "finite":
        try:
            helix = helical_repeat(model)
        except ValueError:
            if transform == "helical":
                raise
    if helix:
        step = min(step, 1 / (6 * helix["repeat"]))
        if length > 0:
            step = min(step, 1 / (6 * length))
    n_r, n_z = int(math.ceil(rg / step)) + 2, int(math.ceil(zg / step)) + 2
    if helix:
        grid = helical_grid(helix, np.arange(n_r) * step, np.arange(n_z) * step, bfactor, length)
    else:
        grid = intensity_rz(model, np.arange(n_r) * step, np.arange(n_z) * step, bfactor)
    if length > 0 and not helix:
        grid = length_broaden(grid, step, length)
    g = Grid(grid, step)
    if misalignment > 0:
        sig = math.radians(misalignment)
        count = max(31, int(math.ceil(12 * sig * float(np.hypot(r, z).max()) / step)) + 1)
        d = np.linspace(-3 * sig, 3 * sig, count)
        w = np.exp(-0.5 * (d / sig) ** 2)
        # The pattern is even in x and, untilted, in y: calculate one quadrant
        # (or the left half) and mirror it.
        ny, nx = r.shape
        cx = (nx + 1) // 2
        cy = (ny + 1) // 2 if map_kind != "film" or tilt == 0 else ny
        part = g.smeared(r[:cy, :cx].ravel(), z[:cy, :cx].ravel(), d, w / w.sum()).reshape(cy, cx)
        part = np.concatenate([part, part[:, :nx - cx][:, ::-1]], axis=1)
        inten = np.concatenate([part, part[:ny - cy][::-1]])
    else:
        inten = g.at(r, z)
    return {"x": x, "y": y, "R": r, "Z": z, "I": inten, "helix": helix}


# -------------------------------------------------------------------- powder

CU_KA1 = 1.5406

# Reflections of one d are merged into one line (their intensities added), so
# the multiplicity is counted and no space-group tables are needed.
_NUM = re.compile(r"([+-]?)(?:(\d+\.?\d*|\.\d+)(?:/(\d+))?\*?)?([xyz])?")


def parse_symop(text):
    """'-y,x-y,z+1/3' -> (rotation[3, 3], translation[3])."""
    parts = text.lower().replace(" ", "").split(",")
    if len(parts) != 3:
        raise ValueError("bad symmetry operation %r" % text)
    rot, tr = np.zeros((3, 3)), np.zeros(3)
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
                rot[i, "xyz".index(var)] += v
            else:
                tr[i] += v
    return rot, tr


def cell_vectors(a, b, c, alpha, beta, gamma):
    """Rows a, b, c with a along x and b in the xy plane (the PDB frame)."""
    al, be, ga = (math.radians(v) for v in (alpha, beta, gamma))
    cx = c * math.cos(be)
    cy = c * (math.cos(al) - math.cos(be) * math.cos(ga)) / math.sin(ga)
    return np.array([[a, 0, 0], [b * math.cos(ga), b * math.sin(ga), 0],
                     [cx, cy, math.sqrt(max(c * c - cx * cx - cy * cy, 0.0))]])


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
        ops = [(np.eye(3), np.zeros(3))]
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
        x = np.array([_cif_float(r[col["_atom_site_fract_" + k]]) for k in "xyz"])
        o = _cif_float(r[col["_atom_site_occupancy"]]) if "_atom_site_occupancy" in col else 1.0
        mine = []
        for rot, tr in ops:
            y = (rot @ x + tr) % 1.0
            if not any(np.abs((y - z + 0.5) % 1.0 - 0.5).max() < 1e-3 for z in mine):
                mine.append(y)
        for y in mine:
            sym.append(el)
            frac.append(y)
            occ.append(o)
    return lat, sym, np.array(frac), np.array(occ)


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
            lat = np.array(v).reshape(3, 3)
    elif ext == ".mvm":
        for k, ln in enumerate(lines):
            if ln.startswith("lattice_vectors:"):
                lat = np.array([[float(t) for t in lines[k + j].split()[:3]] for j in (1, 2, 3)])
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
    return lat, sym, xyz @ np.linalg.inv(lat), np.ones(len(sym))


def structure_factors2(sym, frac, occ, hkl, s, bfactor=0.0):
    """|F(hkl)|^2 = |sum_j occ_j f_j(s) exp(-B s^2) exp(2 pi i h.x_j)|^2, with
    s = sin(theta)/lambda = 1/(2d) per reflection."""
    elements = sorted(set(sym))
    groups = [np.array([i for i, e in enumerate(sym) if e == el]) for el in elements]
    f2 = np.empty(len(s))
    for lo in range(0, len(s), 20000):
        sl = slice(lo, lo + 20000)
        ph = np.exp(2j * np.pi * (frac @ hkl[sl].T))
        tot = 0
        for el, idx in zip(elements, groups):
            tot = tot + form_factor(el, s[sl]) * (occ[idx] @ ph[idx])
        f2[sl] = np.abs(tot * np.exp(-bfactor * s[sl] ** 2)) ** 2
    return f2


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
    c2 = np.asarray(cos_alpha, dtype=float) ** 2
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
    sin_t = np.sin(np.radians(np.asarray(tt, dtype=float)) / 2)
    if mode == "fixed":
        crit = radius * math.radians(angle) / length
        return np.minimum(1.0, sin_t / crit)
    if mode == "auto":
        return sin_t
    return np.ones_like(sin_t)


def apply_slit(refl, mode, length=20.0, radius=240.0, angle=0.5):
    """refl with the divergence-slit factor on every line, I_rel renormalised."""
    if mode == "none":
        return refl
    f = slit_factor(refl["tt"], mode, length, radius, angle)
    refl = dict(refl)
    refl["I"] = refl["I"] * f
    rel = refl["I_rel"] * f
    refl["I_rel"] = 100.0 * rel / max(rel.max(), 1e-300)
    return refl


def powder_reflections(lat, sym, frac, occ, wavelength=CU_KA1, tt_min=5.0,
                       tt_max=90.0, bfactor=0.0, dtol=1e-4, pref=None, pref_r=1.0):
    """Reflections with 2theta in range, equal d merged: a dict of arrays hkl
    [n, 3] (one representative), d, tt (degrees), F (|F|, root-mean-square over
    the merged reflections), mult, I (|F|^2 * mult * Lorentz-polarisation) and
    I_rel (largest = 100), sorted by 2theta.  pref = (h, k, l) with pref_r
    applies March-Dollase to every reflection of a merged line separately,
    so the symmetry equivalents are averaged."""
    recip = np.linalg.inv(lat).T            # rows b_i, a_i . b_j = delta_ij
    gmax = 2 * math.sin(math.radians(tt_max / 2)) / wavelength
    hm = [int(math.floor(gmax * np.linalg.norm(v))) for v in lat]
    ax = [np.arange(-m, m + 1) for m in hm]
    hkl = np.stack(np.meshgrid(*ax, indexing="ij"), -1).reshape(-1, 3)
    g = np.linalg.norm(hkl @ recip, axis=1)
    tt_lo = 2 * np.degrees(np.arcsin(np.clip(wavelength * g / 2, 0, 1)))
    keep = (g > 1e-9) & (g <= gmax * (1 + 1e-12)) & (tt_lo >= tt_min - 1e-9)
    hkl, g = hkl[keep], g[keep]
    f2 = structure_factors2(sym, frac, occ, hkl, g / 2.0, bfactor)
    pw = np.ones(len(g))
    if pref is not None and pref_r != 1.0:
        if pref_r <= 0:
            raise ValueError("the March-Dollase strength must be positive")
        hv = np.array(pref, dtype=float) @ recip
        pw = march_dollase((hkl @ recip) @ hv / (g * np.linalg.norm(hv)), pref_r)
    order = np.argsort(-1.0 / g, kind="stable")      # large d first
    hkl, g, f2, pw = hkl[order], g[order], f2[order], pw[order]
    d = 1.0 / g
    start = 0
    out = {k: [] for k in ("hkl", "d", "tt", "F", "mult", "I")}
    for end in range(1, len(d) + 1):
        if end < len(d) and d[start] - d[end] <= dtol:
            continue
        mem = hkl[start:end]
        neg = (mem < 0).sum(axis=1)
        rep = max(range(len(mem)), key=lambda k: (-neg[k],) + tuple(mem[k]))
        dm = float(d[start:end].mean())
        th = math.asin(wavelength / (2 * dm))
        lp = (1 + math.cos(2 * th) ** 2) / (math.sin(th) ** 2 * math.cos(th))
        out["hkl"].append(mem[rep])
        out["d"].append(dm)
        out["tt"].append(math.degrees(2 * th))
        out["F"].append(math.sqrt(f2[start:end].mean()))
        out["mult"].append(end - start)
        out["I"].append((f2[start:end] * pw[start:end]).sum() * lp)
        start = end
    r = {k: np.array(v) for k, v in out.items()}
    if len(r["d"]) == 0:
        raise ValueError("no reflections between %g and %g degrees" % (tt_min, tt_max))
    o = np.argsort(r["tt"])
    r = {k: v[o] for k, v in r.items()}
    r["I_rel"] = 100.0 * r["I"] / max(r["I"].max(), 1e-300)
    return r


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
    "line" array of "Ka1"/"Ka2", sorted by 2theta.  Ka2 lines beyond tt_max go."""
    lam1, lam2 = DOUBLETS[source]
    sin2 = lam2 / (2 * refl["d"])
    ok = sin2 < 1.0
    tt2 = 2 * np.degrees(np.arcsin(np.where(ok, sin2, 0.0)))
    ok &= tt2 <= tt_max
    r = {k: np.concatenate([v, v[ok]]) for k, v in refl.items() if k != "tt"}
    r["tt"] = np.concatenate([refl["tt"], tt2[ok]])
    r["I_rel"][len(refl["d"]):] *= ratio
    r["line"] = np.array(["Ka1"] * len(refl["d"]) + ["Ka2"] * int(ok.sum()))
    o = np.argsort(r["tt"], kind="stable")
    return {k: v[o] for k, v in r.items()}


# ---------------------------------------------- one reflection, step by step

ABSENT_F = 1e-3      # |F| / sum(f) below this is absent: 1e-6 in the intensity


def _wrap(x):
    """x moved by whole cells to -1/2 .. 1/2."""
    return x - np.rint(x)


def _frac_text(v):
    f = Fraction(float(v)).limit_denominator(12)
    return str(f) if abs(float(f) - v) < 0.01 else "%.3f" % v


def _vec_text(v):
    return "(" + ", ".join(_frac_text(x) for x in v) + ")"


def _maps_onto_itself(lat, sym, frac, occ, rot, tr, tol):
    """Whether x -> rot x + tr puts every atom on one of its own kind."""
    new = frac @ rot.T + tr
    for i in range(len(frac)):
        dist = np.linalg.norm(_wrap(frac - new[i]) @ lat, axis=1)
        if not any(sym[j] == sym[i] and abs(occ[j] - occ[i]) < 1e-3
                   for j in np.nonzero(dist < tol)[0]):
            return False
    return True


def lattice_rotations(lat):
    """Integer matrices, acting on fractional columns, that keep the lengths and
    angles of the cell; the identity first."""
    g = lat @ lat.T
    axis = np.array(np.meshgrid(*[[-1, 0, 1]] * 3, indexing="ij")).reshape(3, -1).T
    tol = 2e-3 * np.trace(g)
    # column j of a rotation is the image of axis j: same length first
    n2 = np.einsum("ni,ij,nj->n", axis, g, axis)
    cols = [axis[np.abs(n2 - g[j, j]) < tol] for j in range(3)]
    out = []
    for u in cols[0]:
        for v in cols[1]:
            if abs(u @ g @ v - g[0, 1]) > tol:
                continue
            for w in cols[2]:
                if abs(u @ g @ w - g[0, 2]) < tol and abs(v @ g @ w - g[1, 2]) < tol:
                    out.append(np.array([u, v, w]).T)
    out.sort(key=lambda r: not np.array_equal(r, np.eye(3)))
    return out


def absence_reason(lat, sym, frac, occ, hkl, tol=0.02):
    """The symmetry operation that forbids hkl, as text, or None.

    An operation x -> R x + t gives F(h) = F(hR) exp(2 pi i h.t), so F = 0 where
    hR = h and h.t is no whole number.  The operations are looked for in the
    atoms themselves: a structure drawn in the Builder names no space group."""
    hkl = np.asarray(hkl)
    kinds = [(e, round(float(o), 3)) for e, o in zip(sym, occ)]
    rare = min(sorted(set(kinds)), key=kinds.count)
    same = [i for i, k in enumerate(kinds) if k == rare]
    for rot in lattice_rotations(lat):
        if not np.array_equal(hkl @ rot, hkl):
            continue
        found = []
        for i in same:
            tr = (frac[i] - rot @ frac[same[0]]) % 1.0
            if abs(_wrap(hkl @ tr)) > 0.05 and _maps_onto_itself(lat, sym, frac, occ, rot, tr, tol):
                found.append(tr)
        if found:
            return _absence_text(lat, sym, frac, occ, hkl, rot, found, tol)
    return None


def _absence_text(lat, sym, frac, occ, hkl, rot, found, tol):
    if np.array_equal(rot, np.eye(3)):
        half = {(1, 1, 0): "C", (1, 0, 1): "B", (0, 1, 1): "A", (1, 1, 1): "I"}
        has = {n for v, n in half.items()
               if _maps_onto_itself(lat, sym, frac, occ, rot, np.array(v) / 2.0, tol)}
        rule = {"A": "k + l", "B": "h + l", "C": "h + k", "I": "h + k + l"}
        if {"A", "B", "C"} <= has:
            return ("the cell is face-centred (F): only reflections with h, k and l "
                    "all even or all odd appear")
        for n in "IABC":
            if n in has and int(hkl @ [k for k, v in half.items() if v == n][0]) % 2:
                return ("the cell is %s-centred: only reflections with %s even appear"
                        % ("body (I)" if n == "I" else n, rule[n]))
        t = found[0]
        return ("every atom is repeated at %s: hx + ky + lz changes by %s, not a whole number"
                % (_vec_text(t), _frac_text(hkl @ t)))
    order, power = 1, rot.copy()
    total = np.eye(3)
    while not np.array_equal(power, np.eye(3)):
        total = total + power
        power = power @ rot
        order += 1
    # the part of the translation along the axis or in the plane; whole cells
    # added to t may leave it longer than needed, so the shortest is taken
    shift = np.array(np.meshgrid(*[[-1, 0, 1]] * 3, indexing="ij")).reshape(3, -1).T
    w = min((total @ (found[0] + s) / order for s in shift),
            key=lambda v: (round(float(np.linalg.norm(v @ lat)), 4), tuple(-np.round(v, 4))))
    what = "a glide plane" if np.linalg.det(rot) < 0 else "a %d-fold screw axis" % order
    return ("%s shifts the atoms by %s: hx + ky + lz changes by %s, not a whole number"
            % (what, _vec_text(w), _frac_text(hkl @ w)))


def _spacing_steps(lat, hkl, g):
    """The formula of 1/d^2 for this cell, and the same with its numbers."""
    a, b, c = np.linalg.norm(lat, axis=1)
    cos = [lat[1] @ lat[2] / (b * c), lat[0] @ lat[2] / (a * c), lat[0] @ lat[1] / (a * b)]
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
    rec = np.linalg.inv(lat).T
    gs = rec @ rec.T
    return ("1/d² = h²a*² + k²b*² + l²c*² + 2hk a*·b* + 2hl a*·c* + 2kl b*·c*",
            " + ".join("%d×(%.5f)" % (n, v) for n, v in
                       ((h * h, gs[0, 0]), (k * k, gs[1, 1]), (l * l, gs[2, 2]),
                        (2 * h * k, gs[0, 1]), (2 * h * l, gs[0, 2]), (2 * k * l, gs[1, 2]))))


def reflection_steps(lat, sym, frac, occ, hkl, wavelength=CU_KA1, bfactor=0.0, dtol=1e-4):
    """Every number between the cell and the intensity of one reflection."""
    hkl = np.array([int(v) for v in hkl])
    if not hkl.any():
        raise ValueError("0 0 0 is the direct beam, not a reflection")
    if wavelength <= 0:
        raise ValueError("the wavelength must be above 0 Å")
    recip = np.linalg.inv(lat).T
    g = float(np.linalg.norm(hkl @ recip))
    d, s = 1.0 / g, g / 2.0
    formula, numbers = _spacing_steps(lat, hkl, g)
    sin_t = wavelength * s
    r = {"hkl": [int(v) for v in hkl], "wavelength": wavelength, "B": bfactor,
         "cell": [float(v) for v in np.linalg.norm(lat, axis=1)],
         "d_formula": formula, "d_numbers": numbers, "inv_d2": g * g, "d": d,
         "s": s, "sin_theta": sin_t, "two_theta": None, "LP": None, "I": None}
    damp = math.exp(-bfactor * s * s)
    f = np.array([float(form_factor(e, s)) for e in sym])
    turns = frac @ hkl
    size = occ * f * damp
    a = size * np.cos(2 * np.pi * turns)
    b = size * np.sin(2 * np.pi * turns)
    r["atoms"] = [{"n": i + 1, "element": sym[i], "x": [float(v) for v in frac[i]],
                   "occupancy": float(occ[i]), "f": float(f[i] * damp),
                   "turns": float(turns[i]), "phase": float(360.0 * (turns[i] % 1.0)),
                   "A": float(a[i]), "B": float(b[i])} for i in range(len(sym))]
    r["A"], r["Bsum"] = float(a.sum()), float(b.sum())
    r["F2"] = r["A"] ** 2 + r["Bsum"] ** 2
    r["F"] = math.sqrt(r["F2"])
    # all hkl with this d share the powder line, whether or not |F| is equal
    n = [int(math.floor(g * np.linalg.norm(v) * 1.001)) for v in lat]
    box = np.stack(np.meshgrid(*[np.arange(-m, m + 1) for m in n], indexing="ij"), -1).reshape(-1, 3)
    gg = np.linalg.norm(box @ recip, axis=1)
    box = box[(gg > 1e-9) & (np.abs(1.0 / np.maximum(gg, 1e-9) - d) <= dtol)]
    f2 = structure_factors2(sym, frac, occ, box, np.full(len(box), s), bfactor)
    r["multiplicity"] = len(box)
    r["same_F"] = int((np.abs(f2 - r["F2"]) <= 1e-3 * max(r["F2"], 1e-6 * size.sum() ** 2)).sum())
    r["F2_line"] = float(f2.sum())
    r["absent"] = bool(r["F"] < ABSENT_F * size.sum())
    r["reason"] = absence_reason(lat, sym, frac, occ, hkl) if r["absent"] else None
    r["centre_at_origin"] = _maps_onto_itself(lat, sym, frac, occ, -np.eye(3), np.zeros(3), 0.02)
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
    y = np.zeros(len(tt))
    half = 10 * fwhm
    for pos, inten in zip(refl["tt"], refl["I_rel"]):
        if inten < 1e-4:
            continue
        lo, hi = np.searchsorted(tt, [pos - half, pos + half])
        x = tt[lo:hi] - pos
        y[lo:hi] += inten * (eta / (1 + 4 * x * x / fwhm ** 2) +
                             (1 - eta) * np.exp(-4 * math.log(2) * x * x / fwhm ** 2))
    return y


def powder_pattern(refl, tt_min=5.0, tt_max=90.0, fwhm=0.1, eta=0.5, step=0.01, keep_area=False):
    """(two_theta grid, intensity with the largest value 100): a pseudo-Voigt
    of the same FWHM and mixing eta (1 = Lorentzian) on every reflection.
    keep_area: every peak keeps its area when fwhm or eta change, the scale
    being the one that puts the largest value of the default shape
    (0.1, 0.5) at 100; a wider peak is then lower."""
    tt = np.arange(tt_min, tt_max + step / 2, step)
    y = _peaks(refl, tt, fwhm, eta)
    if keep_area:
        ref = _peaks(refl, tt, 0.1, 0.5)
        y = y * peak_area(0.1, 0.5) / peak_area(fwhm, eta)
        return tt, 100.0 * y / max(ref.max(), 1e-300)
    return tt, 100.0 * y / max(y.max(), 1e-300)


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
    o = np.argsort(x)
    return np.array(x)[o], np.array(y)[o]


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


def draw_text(img, text, x, y, scale=2, color=60, vertical=False):
    """Draw text with the 5x7 font at pixel (x, y) = top left (vertical: read
    bottom to top, (x, y) the top left of the rotated block)."""
    w = len(text) * 6 * scale
    blk = np.zeros((7 * scale, w), bool)
    for n, ch in enumerate(text):
        g = _G57.get(ch)
        if g is None:
            continue
        for r, row in enumerate(g.split()):
            for c, bit in enumerate(row):
                if bit == "1":
                    blk[r * scale:(r + 1) * scale,
                        (n * 6 + c) * scale:(n * 6 + c + 1) * scale] = True
    if vertical:
        blk = np.rot90(blk)
    hh, ww = blk.shape
    y0, x0 = max(y, 0), max(x, 0)
    hh = min(hh, img.shape[0] - y0)
    ww = min(ww, img.shape[1] - x0)
    if hh > 0 and ww > 0:
        sub = img[y0:y0 + hh, x0:x0 + ww]
        sub[blk[:hh, :ww]] = color


def text_width(text, scale=2):
    return len(text) * 6 * scale


def write_png_rgb(path, rgb):
    """8-bit RGB PNG of a uint8 array [h, w, 3]."""
    raw = b"".join(b"\x00" + row.tobytes() for row in rgb)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" +
                chunk(b"IHDR", struct.pack(">IIBBBBB", rgb.shape[1], rgb.shape[0], 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def draw_line(img, x0, y0, x1, y1, color):
    """One-pixel line, all pixels along the longer axis (no gaps)."""
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    xs = np.round(np.linspace(x0, x1, n + 1)).astype(int)
    ys = np.round(np.linspace(y0, y1, n + 1)).astype(int)
    ok = (xs >= 0) & (xs < img.shape[1]) & (ys >= 0) & (ys < img.shape[0])
    img[ys[ok], xs[ok]] = color


def plot_powder(path, tt, y, measured=None, refl=None, size=(1000, 480)):
    """The pattern as a PNG with 2theta ticks; calculated in blue, measured in
    red.  Drawn with numpy alone, so tick labels use a 3x5 digit font."""
    w, h = size
    img = np.full((h, w, 3), 255, np.uint8)
    l, r, t, b = 80, w - 20, 20, h - 60
    x0, x1 = float(tt[0]), float(tt[-1])
    ymax = 105.0

    def px(v):
        return int(round(l + (v - x0) / (x1 - x0) * (r - l)))

    def py(v):
        return int(round(b - (v / ymax) * (b - t)))

    def text(s, x, yy, scale=2):
        for ch in s:
            bits = _DIGITS.get(ch)
            if bits:
                for k, c in enumerate(bits):
                    if c == "1":
                        img[yy + (k // 3) * scale:yy + (k // 3 + 1) * scale,
                            x + (k % 3) * scale:x + (k % 3 + 1) * scale] = 60
            x += 4 * scale
    img[t, l:r + 1] = img[b, l:r + 1] = 0
    img[t:b + 1, l] = img[t:b + 1, r] = 0
    step = next(s for s in (1, 2, 5, 10, 20, 50) if (x1 - x0) / s <= 12)
    for v in np.arange(math.ceil(x0 / step) * step, x1 + 1e-9, step):
        img[b:b + 6, px(v)] = 0
        lab = "%g" % v
        text(lab, px(v) - 4 * len(lab), b + 12)
    for v in (0, 25, 50, 75, 100):
        img[py(v), l - 6:l + 1] = 0
        lab = "%d" % v
        text(lab, l - 10 - 8 * len(lab), py(v) - 5)
    for curve, color in ((measured, (205, 40, 40)), (y, (20, 60, 170))):
        if curve is None:
            continue
        cols = np.clip(np.round(l + (tt - x0) / (x1 - x0) * (r - l)).astype(int), l, r)
        xs, ys = [], []
        for c in np.unique(cols):
            v = curve[(cols == c) & np.isfinite(curve)]
            if len(v):
                xs.append(c)
                ys.append(py(min(v.max(), ymax)))
        for k in range(len(xs) - 1):
            draw_line(img, xs[k], ys[k], xs[k + 1], ys[k + 1], color)
    title = "2\u03b8 (\u00b0)"
    draw_text(img, title, (l + r) // 2 - text_width(title) // 2, h - 22, 2)
    ytitle = "Relative intensity"
    draw_text(img, ytitle, 6, (t + b) // 2 - text_width(ytitle) // 2, 2, vertical=True)
    write_png_rgb(path, img)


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
    meas = None
    if a.measured:
        mx, my = read_measured(a.measured)
        sel = (mx >= a.tt_min) & (mx <= a.tt_max)
        if not sel.any():
            raise ValueError("%s has no points between %g and %g degrees" % (a.measured, a.tt_min, a.tt_max))
        meas = np.interp(tt, mx, my / my[sel].max() * 100.0, left=np.nan, right=np.nan)
    shown = refl["I_rel"] >= a.min_intensity
    rows = [("h", "k", "l", "d", "two_theta", "F", "mult", "I_rel") + (("line",) if doublet else ())]
    for k in np.nonzero(shown)[0]:
        rows.append(tuple(["%d" % v for v in refl["hkl"][k]] +
                          ["%.5f" % refl["d"][k], "%.4f" % refl["tt"][k], "%.4f" % refl["F"][k],
                           "%d" % refl["mult"][k], "%.4f" % refl["I_rel"][k]] +
                          ([str(refl["line"][k])] if doublet else [])))
    if a.table:
        with open(a.table, "w", newline="") as f:
            csv.writer(f).writerows(rows)
    for out in a.out or []:
        ext = os.path.splitext(out)[1].lower()
        if ext == ".png":
            plot_powder(out, tt, y, meas)
        elif ext == ".csv":
            with open(out, "w", newline="") as f:
                w = csv.writer(f)
                w.writerow(["two_theta", "intensity"] + (["measured"] if meas is not None else []))
                for k in range(len(tt)):
                    row = ["%.2f" % tt[k], "%.5g" % y[k]]
                    if meas is not None:
                        row.append("%.5g" % meas[k] if np.isfinite(meas[k]) else "")
                    w.writerow(row)
        else:
            raise ValueError("--out: unknown extension %r (png, csv)" % ext)
    n = int(shown.sum())
    info = {"atoms": len(sym), "wavelength": wl, "doublet": bool(doublet), "two_theta": [a.tt_min, a.tt_max],
            "fwhm": a.fwhm, "eta": a.eta, "B": a.B, "pref": parse_hkl(a.pref), "pref_r": a.pref_r,
            "slit": a.slit, "reflections": n,
            "lattice": [[round(float(v), 6) for v in row] for row in lat],
            "seconds": round(time.time() - t0, 2)}
    if a.json:
        info["table"] = [{"hkl": [int(v) for v in refl["hkl"][k]], "d": float(refl["d"][k]),
                          "two_theta": float(refl["tt"][k]), "F": float(refl["F"][k]),
                          "mult": int(refl["mult"][k]), "I_rel": float(refl["I_rel"][k])} |
                         ({"line": str(refl["line"][k])} if doublet else {})
                         for k in np.nonzero(shown)[0]]
        print(json.dumps(info))
    else:
        print("%d atoms, %d reflections between %g and %g° 2θ (%g Å)" % (
            info["atoms"], n, a.tt_min, a.tt_max, wl))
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
    x = np.radians(np.asarray(tt, dtype=float))
    return (1 + np.cos(x) ** 2) / np.sin(x)


def lp_powder(tt):
    """Lorentz-polarisation factor of a powder line, as in the pattern:
    (1 + cos^2 2theta) / (sin^2 theta cos theta)."""
    x = np.radians(np.asarray(tt, dtype=float))
    return (1 + np.cos(x) ** 2) / (np.sin(x / 2) ** 2 * np.cos(x / 2))


def factor_curves(species, tt, wavelength):
    """{"s": sin(theta)/lambda, "f": {name: f}, "LP_single", "LP_powder"} on the
    2theta grid tt (degrees)."""
    tt = np.asarray(tt, dtype=float)
    s = np.sin(np.radians(tt / 2)) / wavelength
    return {"two_theta": tt, "s": s,
            "f": {k: form_factor(k, s) for k in species},
            "LP_single": lp_single(tt), "LP_powder": lp_powder(tt)}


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
    if np.sin(np.radians(a.tt_max / 2)) / wl > 2.0:
        notes.append("sin theta/lambda is beyond the range of the fit (2 per angstrom)")
    tt = np.arange(a.tt_min, a.tt_max + a.step / 2, a.step)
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
    xyz, q = np.asarray(xyz, float), np.asarray(q, float)
    n = len(symbols)
    occ = np.ones(n) if occupancy is None else np.asarray(occupancy, float)
    if (not n or xyz.shape != (n, 3) or q.ndim != 1 or not len(q) or
            occ.shape != (n,) or not np.isfinite(xyz).all() or
            not np.isfinite(q).all() or np.any(q < 0) or
            not np.isfinite(occ).all() or np.any(occ < 0) or
            not np.isfinite(bfactor) or bfactor < 0):
        raise ValueError("Debye needs finite coordinates, nonnegative q, occupancies and B")
    if method == "auto":
        method = "direct" if n <= DEBYE_DIRECT_LIMIT else "histogram"
    if method not in ("direct", "histogram"):
        raise ValueError("Debye method must be auto, direct or histogram")
    elements = sorted(set(symbols))
    groups = [np.array([i for i, s in enumerate(symbols) if s == el]) for el in elements]
    s = q / (4 * np.pi)
    factors = [form_factor(el, s) * np.exp(-bfactor * s * s) for el in elements]
    result = sum(f * f * np.sum(occ[g] ** 2) for f, g in zip(factors, groups))

    def pair_sum(dist, weight):
        out = np.zeros(len(q))
        # Bound the working array independently of atom count and angular grid.
        for lo in range(0, len(dist), 4096):
            d, w = dist[lo:lo + 4096], weight[lo:lo + 4096]
            for j in range(0, len(q), 128):
                out[j:j + 128] += np.sinc(q[j:j + 128, None] * d / np.pi) @ w
        return out

    for ia, ga in enumerate(groups):
        for ib in range(ia, len(groups)):
            gb = groups[ib]
            pair = np.zeros(len(q))
            hist = np.zeros(1)
            for k, i in enumerate(ga):
                js = gb[k + 1:] if ia == ib else gb
                if not len(js):
                    continue
                distances = np.linalg.norm(xyz[js] - xyz[i], axis=1)
                weights = occ[i] * occ[js]
                if method == "histogram":
                    bins = np.rint(distances / DEBYE_BIN_WIDTH).astype(np.int64)
                    counts = np.bincount(bins, weights=weights)
                    if len(counts) > len(hist):
                        hist = np.pad(hist, (0, len(counts) - len(hist)))
                    hist[:len(counts)] += counts
                else:
                    pair += pair_sum(distances, weights)
            if method == "histogram":
                used = np.flatnonzero(hist)
                pair = pair_sum(used * DEBYE_BIN_WIDTH, hist[used])
            result += 2 * factors[ia] * factors[ib] * pair
    return result


def run_debye(a):
    t0 = time.time()
    if (not all(math.isfinite(v) for v in (a.wavelength, a.tt_min, a.tt_max, a.step, a.B)) or
            a.wavelength <= 0 or a.step <= 0 or a.B < 0 or
            not 0 <= a.tt_min < a.tt_max < 180 or a.step > a.tt_max - a.tt_min):
        raise ValueError("Debye needs wavelength/step > 0, B >= 0 and 0 <= tt-min < tt-max < 180")
    if os.path.splitext(a.structure)[1].lower() == ".cif":
        lat, sym, frac, occ = read_periodic(a.structure)
        xyz = frac @ lat
    else:
        sym, xyz = read_structure(a.structure)
        occ = np.ones(len(sym))
    idx = parse_selection(a.select, len(sym))
    sym, xyz, occ = [sym[i] for i in idx], xyz[idx], occ[idx]
    doublet = a.source is not None if a.doublet is None else a.doublet
    if doublet and not a.source:
        raise ValueError("--doublet needs --source cu, mo or co")
    wl = DOUBLETS[a.source][0] if a.source else a.wavelength
    tt = np.arange(a.tt_min, a.tt_max + a.step * 0.5, a.step)
    tt = tt[tt <= a.tt_max + 1e-9]
    q = 4 * np.pi * np.sin(np.radians(tt / 2)) / wl
    raw = debye_intensity(sym, xyz, q, occ, a.B)
    if doublet:
        q2 = q * wl / DOUBLETS[a.source][1]
        raw = (raw + KA2_RATIO * debye_intensity(sym, xyz, q2, occ, a.B)) / (1 + KA2_RATIO)
    y = 100 * raw / max(float(raw.max()), 1e-300)
    meas = None
    if a.measured:
        mx, my = read_measured(a.measured)
        sel = (mx >= a.tt_min) & (mx <= a.tt_max)
        if not sel.any() or my[sel].max() <= 0:
            raise ValueError("measured pattern needs positive intensity in the requested range")
        meas = np.interp(tt, mx, my / my[sel].max() * 100, left=np.nan, right=np.nan)
    for out in a.out or []:
        ext = os.path.splitext(out)[1].lower()
        if ext == ".png":
            plot_powder(out, tt, y, meas)
        elif ext == ".csv":
            with open(out, "w", newline="") as f:
                w = csv.writer(f)
                w.writerow(["two_theta", "intensity"] + (["measured"] if meas is not None else []))
                for k in range(len(tt)):
                    row = ["%.8g" % tt[k], "%.8g" % y[k]]
                    if meas is not None:
                        row.append("%.8g" % meas[k] if np.isfinite(meas[k]) else "")
                    w.writerow(row)
        else:
            raise ValueError("--out: unknown extension %r (png, csv)" % ext)
    method = "direct" if len(sym) <= DEBYE_DIRECT_LIMIT else "histogram"
    info = {"atoms": len(sym), "wavelength": wl, "doublet": bool(doublet),
            "two_theta": [a.tt_min, a.tt_max], "B": a.B, "method": method,
            "bin_width": DEBYE_BIN_WIDTH if method == "histogram" else 0,
            "seconds": round(time.time() - t0, 2)}
    if a.json:
        info.update({"angles": tt.tolist(), "q": q.tolist(),
                     "raw_intensity": raw.tolist(), "intensity": y.tolist()})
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
    Ewald limit 2/lambda.  Returns hkl [n, 3], xy [n, 2] (in-plane position,
    1/Angstrom, origin at the layer's foot point), d, F (|F|), I (|F|^2), the
    in-plane (a*, b*, c*) projections and the layer's height above the origin.
    The origin (000) is left out."""
    zone = np.array([int(v) for v in zone])
    if not zone.any():
        raise ValueError("the zone axis [u v w] must not be 0 0 0")
    recip = np.linalg.inv(lat).T
    gmax = 1.0 / dmin
    if wavelength:
        gmax = min(gmax, 2.0 / wavelength)
    t = zone @ lat
    nrm = t / np.linalg.norm(t)
    height = offset / np.linalg.norm(t)
    if height > gmax:
        raise ValueError("layer %d is beyond the resolution limit" % offset)
    # in-plane reciprocal axes (those perpendicular to the zone axis) are drawn
    # as they are; with none, their projections; a* right, then c* or b* up
    flat = [k for k, v in enumerate(recip) if abs(v @ nrm) < 1e-6 * np.linalg.norm(v)]
    if flat:
        e1 = recip[flat[0]] / np.linalg.norm(recip[flat[0]])
    else:
        inpl = [v - (v @ nrm) * nrm for v in recip]
        e1 = inpl[0] / np.linalg.norm(inpl[0])
    e2 = np.cross(nrm, e1)
    if len(flat) > 1 and recip[flat[1]] @ e2 < 0:
        e2 = -e2
    hm = [int(math.floor(gmax * np.linalg.norm(v))) for v in lat]
    ax = [np.arange(-m, m + 1) for m in hm]
    hkl = np.stack(np.meshgrid(*ax, indexing="ij"), -1).reshape(-1, 3)
    hkl = hkl[hkl @ zone == offset]
    g = hkl @ recip
    glen = np.linalg.norm(g, axis=1)
    keep = (glen > 1e-9) & (glen <= gmax * (1 + 1e-12))
    hkl, g, glen = hkl[keep], g[keep], glen[keep]
    xy = np.stack([g @ e1, g @ e2], axis=1)
    f2 = (structure_factors2(sym, frac, occ, hkl, glen / 2.0, bfactor)
          if len(hkl) else np.zeros(0))
    axes = [np.array([v @ e1, v @ e2]) if (k in flat or not flat) and
            np.linalg.norm([v @ e1, v @ e2]) > 1e-6 else np.zeros(2)
            for k, v in enumerate(recip)]
    imax = float(f2.max()) if len(f2) else 1.0
    if scale_to == "crystal":
        imax = max(crystal_imax(lat, sym, frac, occ, gmax, bfactor), imax)
    return {"hkl": hkl, "xy": xy, "d": 1.0 / glen, "F": np.sqrt(f2), "I": f2,
            "axes": axes, "height": float(height), "gmax": float(gmax), "imax": imax}


def crystal_imax(lat, sym, frac, occ, gmax, bfactor=0.0, chunk=20000):
    """Strongest |F|^2 of the whole crystal within |G| <= gmax (000 left out):
    the one scale every layer is drawn on, so layers and crystals compare."""
    recip = np.linalg.inv(lat).T
    hm = [int(math.floor(gmax * np.linalg.norm(v))) for v in lat]
    hkl = np.stack(np.meshgrid(*[np.arange(-m, m + 1) for m in hm], indexing="ij"),
                   -1).reshape(-1, 3)
    glen = np.linalg.norm(hkl @ recip, axis=1)
    keep = (glen > 1e-9) & (glen <= gmax * (1 + 1e-12))
    hkl, glen = hkl[keep], glen[keep]
    best = 0.0
    for i in range(0, len(hkl), chunk):
        f2 = structure_factors2(sym, frac, occ, hkl[i:i + chunk], glen[i:i + chunk] / 2.0, bfactor)
        if len(f2):
            best = max(best, float(f2.max()))
    return best


def layer_spot_radius(i, imax, mode, decades, rmax):
    """Disc radius for intensities i: the disc area is proportional to I
    (linear), to sqrt(I) (sqrt) or to the log of I over `decades` (log)."""
    q = np.clip(np.asarray(i, float) / max(imax, 1e-300), 0, 1)
    if mode == "linear":
        a = q
    elif mode == "sqrt":
        a = np.sqrt(q)
    else:
        with np.errstate(divide="ignore"):
            a = np.clip(1 + np.log10(np.maximum(q, 1e-300)) / decades, 0, 1)
    return rmax * np.sqrt(a)


def fill_disc(img, cx, cy, rad, color, ring=False):
    r = int(math.ceil(rad)) + 1
    y0, y1 = max(int(cy) - r, 0), min(int(cy) + r + 1, img.shape[0])
    x0, x1 = max(int(cx) - r, 0), min(int(cx) + r + 1, img.shape[1])
    if y1 <= y0 or x1 <= x0:
        return
    yy, xx = np.mgrid[y0:y1, x0:x1]
    d2 = (yy - cy) ** 2 + (xx - cx) ** 2
    m = (d2 >= (rad - 1.0) ** 2) & (d2 <= rad ** 2) if ring else d2 <= rad ** 2
    img[y0:y1, x0:x1][m] = color


def layer_scale(lay, size):
    """Pixels per 1/Angstrom of the layer picture (the origin is its centre)."""
    ext = max(float(np.sqrt(max(lay["gmax"] ** 2 - lay["height"] ** 2, 0.0))), 1e-6)
    return (size / 2.0 - 40) / ext


def layer_rmax(lay, size):
    """Radius in pixels of the largest disc: under half the closest spot spacing."""
    spacing = min([np.linalg.norm(a) for a in lay["axes"] if np.linalg.norm(a) > 1e-6] or [1.0])
    return max(3.0, min(0.45 * spacing * layer_scale(lay, size), 30.0))


def plot_layer(path, lay, label, mode="log", decades=3.0, show_absent=False,
               size=700, absent_tol=1e-6):
    """Precession-style picture of the layer: a disc per spot, white background,
    the in-plane reciprocal axes labelled, absent spots as open circles."""
    img = np.full((size, size, 3), 255, np.uint8)
    xy, ii = lay["xy"], lay["I"]
    cx = cy = size / 2.0
    scale = layer_scale(lay, size)

    def pos(p):
        return cx + p[0] * scale, cy - p[1] * scale
    imax = lay["imax"]
    rmax = layer_rmax(lay, size)
    absent = ii < absent_tol * imax
    rad = layer_spot_radius(ii, imax, mode, decades, rmax)
    for k in np.argsort(-ii):
        x, y = pos(xy[k])
        if absent[k]:
            if show_absent:
                fill_disc(img, x, y, 3.5, (150, 150, 150), ring=True)
        else:
            fill_disc(img, x, y, max(rad[k], 1.2), (15, 15, 15))
    ox, oy = pos((0, 0))
    img[int(oy) - 4:int(oy) + 5, int(ox)] = (200, 40, 40)
    img[int(oy), int(ox) - 4:int(ox) + 5] = (200, 40, 40)
    for lab, a, col in zip("abc", lay["axes"], ((20, 60, 170),) * 3):
        n = np.linalg.norm(a)
        if n < 1e-6:
            continue
        ex, ey = pos(a)
        draw_line(img, int(ox), int(oy), int(ex), int(ey), col)
        u = a / n
        for sgn in (1, -1):
            hx, hy = ex - 9 * u[0] + sgn * 4 * u[1], ey + 9 * u[1] + sgn * 4 * u[0]
            draw_line(img, int(ex), int(ey), int(hx), int(hy), col)
        draw_text(img, lab + "*", int(ex + 8 * u[0]) - 6, int(ey - 8 * u[1]) - 7, 2, col)
    draw_text(img, label.upper(), 12, 10, 2, 0)
    write_png_rgb(path, img)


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
    absent = ii < a.absent_tol * imax
    order = np.lexsort((lay["hkl"][:, 2], lay["hkl"][:, 1], lay["hkl"][:, 0]))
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
    info = {"atoms": len(sym), "zone": [int(v) for v in zone], "offset": offset,
            "resolution": a.resolution, "gmax": lay["gmax"], "height": lay["height"],
            "reflections": int(len(ii)), "absent": int(absent.sum()),
            "axes": [[float(v) for v in x] for x in lay["axes"]],
            "lattice": [[round(float(v), 6) for v in row] for row in lat],
            "seconds": round(time.time() - t0, 2)}
    if a.json:
        info["table"] = [{"hkl": [int(v) for v in lay["hkl"][k]],
                          "xy": [float(v) for v in lay["xy"][k]], "d": float(lay["d"][k]),
                          "F": float(lay["F"][k]), "I": float(ii[k]),
                          "I_rel": float(100.0 * ii[k] / imax), "absent": bool(absent[k])}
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
    ax = np.asarray(axis, float)
    ax = ax / np.linalg.norm(ax)
    k = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    t = math.radians(deg)
    return np.eye(3) + math.sin(t) * k + (1 - math.cos(t)) * k @ k


def orientation_matrix(text):
    """Crystal orientation U (crystal Cartesian -> lab) from 'e1,e2,e3' Euler
    angles in degrees (z, x, z) or 'random:SEED' (uniform in rotation)."""
    if text.startswith("random:"):
        q = np.random.default_rng(int(text[7:])).normal(size=4)
        q /= np.linalg.norm(q)
        w, x, y, z = q
        return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                         [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                         [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
    e = [float(t) for t in text.split(",")]
    if len(e) != 3:
        raise ValueError("--orient is 'a,b,c' (Euler angles, degrees) or 'random:SEED'")
    return rotation([0, 0, 1], e[0]) @ rotation([1, 0, 0], e[1]) @ rotation([0, 0, 1], e[2])


def spindle_axis(text):
    """Rotation axis in the lab (x right, y up, z along the beam): x, y, z or
    'a,b,c'; a unit vector."""
    t = text.strip().lower()
    v = {"x": [1, 0, 0], "y": [0, 1, 0], "z": [0, 0, 1]}.get(t)
    if v is None:
        v = [float(p) for p in t.split(",")]
    if len(v) != 3 or not any(v):
        raise ValueError("--axis is x, y, z or 'a,b,c'")
    v = np.array(v, float)
    return v / np.linalg.norm(v)


def frame_reflections(lat, sym, frac, occ, wavelength, phi, osc, axis, U, distance,
                      size, bfactor=0.0):
    """Reflections whose reciprocal-lattice point crosses the Ewald sphere while
    the crystal turns from phi to phi + osc degrees about axis.  The beam is +z,
    the detector the plane z = distance with half-width size/2 (mm).  The
    crossing angle comes from g_z(phi) = -lambda |g|^2 / 2, which is
    A cos + B sin = const, solved in closed form (two roots per reflection).
    Returns arrays hkl, x, y (mm), phi, tt (deg), d, I (|F|^2 L P exp(-2 B s^2)
    with L the rotation Lorentz factor and P the unpolarised factor)."""
    recip = np.linalg.inv(lat).T
    half = size / 2.0
    tt_max = math.atan(half * math.sqrt(2.0) / distance)
    gmax = 2 * math.sin(tt_max / 2) / wavelength
    hm = [int(math.floor(gmax * np.linalg.norm(v))) for v in lat]
    ax = [np.arange(-m, m + 1) for m in hm]
    hkl = np.stack(np.meshgrid(*ax, indexing="ij"), -1).reshape(-1, 3)
    g0 = (hkl @ recip) @ U.T
    gl = np.linalg.norm(g0, axis=1)
    keep = (gl > 1e-9) & (gl <= gmax * (1 + 1e-12))
    hkl, g0, gl = hkl[keep], g0[keep], gl[keep]
    f2 = structure_factors2(sym, frac, occ, hkl, gl / 2.0, bfactor)
    # Retain extinct reflections for picking, before the relative cutoff.
    absent = f2 < 1e-6 * max(float(f2.max()) if len(f2) else 0.0, 1e-300)
    n = axis
    ng = g0 @ n
    cross = np.cross(n, g0)
    # g_z(phi) = A cos(phi) + B sin(phi) + C
    a_, b_, c_ = g0[:, 2] - n[2] * ng, cross[:, 2], n[2] * ng
    target = -wavelength * gl ** 2 / 2.0 - c_
    r = np.hypot(a_, b_)
    inside = np.abs(target) < r * (1 - 1e-12)
    out = {k: [] for k in ("hkl", "x", "y", "phi", "tt", "d", "I", "F", "absent")}
    for sgn in (1.0, -1.0):
        w = np.arccos(np.clip(target / np.maximum(r, 1e-300), -1, 1))
        ph = np.degrees(np.arctan2(b_, a_) + sgn * w)
        rel = np.mod(ph - phi, 360.0)
        hit = inside & (rel <= osc)
        if osc >= 360.0:
            hit = inside
        idx = np.nonzero(hit)[0]
        for i in idx:
            R = rotation(n, ph[i])
            kout = R @ g0[i] + np.array([0, 0, 1.0 / wavelength])
            if kout[2] <= 0:
                continue
            x, y = distance * kout[0] / kout[2], distance * kout[1] / kout[2]
            if abs(x) >= half or abs(y) >= half:
                continue
            tt = math.acos(min(1.0, kout[2] * wavelength))
            lor = 1.0 / max(math.sqrt(max(r[i] ** 2 - target[i] ** 2, 0.0)), 1e-3 * r[i])
            pol = (1 + math.cos(tt) ** 2) / 2.0
            out["hkl"].append(hkl[i])
            out["x"].append(x)
            out["y"].append(y)
            out["phi"].append(ph[i] % 360.0)
            out["tt"].append(math.degrees(tt))
            out["d"].append(1.0 / gl[i])
            out["I"].append(f2[i] * lor * pol)
            out["F"].append(math.sqrt(max(f2[i], 0.0)))
            out["absent"].append(bool(absent[i]))
    res = {k: np.array(v) for k, v in out.items()}
    if not len(res["I"]):
        res["hkl"] = np.zeros((0, 3), int)
        return res
    o = np.lexsort((res["phi"], res["hkl"][:, 2], res["hkl"][:, 1], res["hkl"][:, 0]))
    return {k: v[o] for k, v in res.items()}


def frame_image(refl, size, distance, pixels, wavelength, mosaic=0.0, noise=True,
                seed=1, beamstop=True):
    """Detector counts [pixels, pixels] (row 0 = top, y up): each reflection as a
    point, blurred (1.5 px detector point spread, plus the mosaic spread seen at
    the detector), on a background that rises toward the beam, with Poisson
    noise and a round beamstop.  Intensities are scaled so the strongest
    spot holds 6e4 counts."""
    mm = size / pixels
    img = np.zeros((pixels, pixels))
    ix = np.floor((refl["x"] + size / 2) / mm).astype(int)
    iy = np.floor((size / 2 - refl["y"]) / mm).astype(int)
    m = (ix >= 0) & (ix < pixels) & (iy >= 0) & (iy < pixels)
    if "absent" in refl:
        m &= ~refl["absent"].astype(bool)
    np.add.at(img, (iy[m], ix[m]), refl["I"][m])
    sig = math.hypot(1.5, 0.5 * distance * math.radians(mosaic) / mm)
    yy, xx = np.mgrid[-pixels // 2:pixels - pixels // 2, -pixels // 2:pixels - pixels // 2]
    ker = np.exp(-(xx ** 2 + yy ** 2) / (2 * sig ** 2))
    ker /= ker.sum()
    img = np.fft.irfft2(np.fft.rfft2(img) * np.fft.rfft2(np.fft.ifftshift(ker)), s=img.shape)
    img = np.clip(img, 0, None)
    if img.max() > 0:
        img *= 6e4 / img.max()
    yy, xx = np.mgrid[0:pixels, 0:pixels]
    rr = np.hypot(xx - pixels / 2, yy - pixels / 2) * mm
    img = img + 30 + 45 * np.exp(-rr / 10) + 10 * np.exp(-rr / 50)
    if noise:
        img = np.random.default_rng(seed).poisson(img).astype(float)
    if beamstop:
        stop = rr < 3.0
        img[stop] = 5.0
    return img


def frame_display(counts, gamma, dark):
    """RGB uint8: counts stretched between the 2nd percentile and a quarter of
    the 99.97th, so weak spots show; dark spots on light by default."""
    lo = np.percentile(counts, 2)
    hi = max(np.percentile(counts, 99.97) * 0.25, lo + 1)
    v = np.clip((counts - lo) / (hi - lo), 0, 1) ** gamma
    if not dark:
        g = np.round(255 * (1 - v)).astype(np.uint8)
        return np.stack([g, g, g], -1)
    stops = np.array([[0, 0, 0], [60, 10, 110], [200, 50, 60], [250, 170, 30], [255, 255, 200]], float)
    pos = v * (len(stops) - 1)
    k = np.minimum(pos.astype(int), len(stops) - 2)
    f = (pos - k)[..., None]
    return np.round(stops[k] * (1 - f) + stops[k + 1] * f).astype(np.uint8)


def frame_overlays(rgb, refl, size, distance, wavelength, label=0, rings=None, dark=False):
    """Teaching overlays drawn on the picture only: hkl next to the `label`
    strongest spots and circles at the d values in `rings` (Angstrom) with d and
    2theta."""
    pixels = rgb.shape[0]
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
        ang = np.linspace(0, 2 * math.pi, max(int(2 * math.pi * rad * sc), 16))
        for a0, a1 in zip(ang[:-1], ang[1:]):
            x0, y0 = px(rad * math.cos(a0), rad * math.sin(a0))
            x1, y1 = px(rad * math.cos(a1), rad * math.sin(a1))
            draw_line(rgb, int(round(x0)), int(round(y0)), int(round(x1)), int(round(y1)), col_ring)
        text = "%.2f (%.1f°)" % (d, math.degrees(tt))
        for deg in (50, 130, 20, 160, 80):
            x, y = px(rad * math.cos(math.radians(deg)), rad * math.sin(math.radians(deg)))
            if 4 < x < pixels - text_width(text, 2) - 4 and 14 < y < pixels - 4:
                draw_text(rgb, text, int(x) + 3, int(y) - 14, 2, col_ring)
                break
    if label > 0 and len(refl["I"]):
        for i in np.argsort(-refl["I"])[:label]:
            x, y = px(refl["x"][i], refl["y"][i])
            h, k, l = (int(v) for v in refl["hkl"][i])
            draw_text(rgb, "%d %d %d" % (h, k, l), int(x) + 7, int(y) - 14, 2, col_txt)


def run_frame(a):
    lat, sym, frac, occ = read_periodic(a.structure, a.ions)
    lam = a.wavelength or DOUBLETS[a.source or "mo"][0]
    if a.wavelength and a.source:
        raise ValueError("give --wavelength or --source, not both")
    axis = spindle_axis(a.axis)
    U = orientation_matrix(a.orient)
    refl = frame_reflections(lat, sym, frac, occ, lam, a.phi, a.osc, axis, U, a.distance,
                             a.size, a.B)
    counts = frame_image(refl, a.size, a.distance, a.pixels, lam, a.mosaic, a.noise,
                         a.seed, a.beamstop)
    rows = [("h", "k", "l", "x", "y", "phi", "tt", "d", "I", "F", "absent")]
    for i in range(len(refl["I"])):
        rows.append(tuple(["%d" % v for v in refl["hkl"][i]] +
                          ["%.5f" % refl[k][i] for k in ("x", "y", "phi", "tt", "d")] +
                          ["%.5g" % refl["I"][i], "%.8g" % refl["F"][i],
                           "1" if refl["absent"][i] else "0"]))
    for out in a.out or []:
        ext = os.path.splitext(out)[1].lower()
        if ext == ".png":
            rgb = frame_display(counts, a.gamma, a.dark)
            rings = [float(t) for t in a.rings.split(",")] if a.rings else None
            frame_overlays(rgb, refl, a.size, a.distance, lam, a.label, rings, a.dark)
            write_png_rgb(out, rgb)
        elif ext == ".npy":
            np.save(out, counts)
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
        len(refl["I"]), a.phi, a.phi + a.osc, lam, a.pixels, a.pixels))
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
        axis = xyz[idx[-1]] - xyz[idx[0]]
    model = Model([sym[i] for i in idx], xyz[idx], axis)
    pat = fibre_pattern(model, a.wavelength, a.distance, a.film_size, a.pixels, a.B,
                        a.length_broadening, a.misalignment, a.tilt, a.map,
                        a.rmax, a.zmax, a.step, a.transform)
    s2 = pat["R"] ** 2 + pat["Z"] ** 2
    shown = scale_display(pat["I"], s2, a.beamstop, a.scale, a.decades, a.gamma)
    if a.invert:
        shown = 1 - shown
    for out in a.out or []:
        ext = os.path.splitext(out)[1].lower()
        if ext == ".png":
            write_png(out, shown)
        elif ext == ".npy":
            np.save(out, pat["I"])
        elif ext == ".csv":
            # One format per image row: csv.writer took a second for 600 x 600.
            with open(out, "w", newline="") as f:
                f.write("x,y,R,Z,I\r\n")
                line = "%.6g,%.6g,%.6g,%.6g,%.6g\r\n" * pat["x"].shape[1]
                for row in np.stack([pat[k] for k in ("x", "y", "R", "Z", "I")], axis=-1):
                    f.write(line % tuple(row.ravel().tolist()))
        else:
            raise ValueError("--out: unknown extension %r (png, npy, csv)" % ext)
    info = {"atoms": int(len(idx)), "axis": [round(float(v), 6) for v in model.axis],
            "map": a.map, "pixels": a.pixels, "wavelength": a.wavelength,
            "distance_mm": a.distance, "film_mm": a.film_size,
            "max_intensity": float(pat["I"].max()), "seconds": round(time.time() - t0, 2)}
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
    fa.add_argument("--out", action="append", help="write a .csv (may be repeated)")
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
                   help="crystal orientation: Euler angles 'a,b,c' (degrees) or random:SEED")
    r.add_argument("--distance", type=float, default=90.0, help="crystal to detector, mm")
    r.add_argument("--size", type=float, default=150.0, help="detector edge, mm")
    r.add_argument("--pixels", type=int, default=1000, help="image edge, pixels")
    r.add_argument("--B", type=float, default=1.5, help="isotropic B, Angstrom^2")
    r.add_argument("--mosaic", type=float, default=0.2, help="mosaic spread, degrees")
    r.add_argument("--noise", action=argparse.BooleanOptionalAction, default=True,
                   help="Poisson counting noise")
    r.add_argument("--seed", type=int, default=1, help="noise seed")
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
