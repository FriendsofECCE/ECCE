#!/usr/bin/env python3
"""ecce-isotopes (#1225): isotope pattern (mass spectrum) of a chemical formula.

Wx-free.  The formula may have brackets, hydrate dots, isotopes (D, T, 13C,
[13C]) and a charge ("Fe(CN)6 3-", "[W6O19]2-", "C2H5+").  Adducts add or remove
ions ("H", "Na", "-H", "2H", "NH4").  The pattern is the exact convolution of
the isotope distributions of the atoms: one stick per isotopic composition,
sticks closer than m/R (R = resolving power) merged into their centroid.  The
panel in the Builder runs `ecce-isotopes FORMULA --json`.

Masses and abundances: config/IsotopeData.csv.  m/z = (mass - z m_e) / |z|.

Usage: ecce-isotopes FORMULA [--charge N] [--adduct H,Na,-H,...]
          [--resolution R] [--min-intensity PERCENT] [--fwhm DA | --sigma DA]
          [--csv FILE] [--json]
"""
import argparse
import csv
import json
import math
import os
import re
import sys

ELECTRON_MASS = 0.000548579909065   # u, CODATA 2018
_here = os.path.dirname(os.path.realpath(__file__))

# Ions that adducts name; value (formula, charge).  Neutral losses and
# additions have charge 0.
ADDUCT_IONS = {
    "H": ("H", 1), "Li": ("Li", 1), "Na": ("Na", 1), "K": ("K", 1),
    "NH4": ("NH4", 1), "Ag": ("Ag", 1), "Cl": ("Cl", -1), "Br": ("Br", -1),
    "I": ("I", -1), "F": ("F", -1), "HCOO": ("CHO2", -1),
    "CH3COO": ("C2H3O2", -1), "H2O": ("H2O", 0), "NH3": ("NH3", 0),
    "CH3OH": ("CH4O", 0), "ACN": ("C2H3N", 0), "CO2": ("CO2", 0),
}


class IsotopeError(Exception):
    pass


_table = None


def data_path():
    home = os.environ.get("ECCE_HOME")
    for base in ([os.path.join(home, "data", "client", "config")] if home else []) + \
                [os.path.join(_here, "..", "data", "client", "config")]:
        p = os.path.join(base, "IsotopeData.csv")
        if os.path.exists(p):
            return p
    raise IsotopeError("IsotopeData.csv not found")


def load_table(path=None):
    """{symbol: {A: (mass, fraction)}} with fractions summing to 1 (or 0)."""
    global _table
    if _table is not None and path is None:
        return _table
    t = {}
    with open(path or data_path()) as f:
        for row in csv.reader(l for l in f if not l.startswith("#")):
            if len(row) < 5:
                continue
            t.setdefault(row[1], {})[int(row[2])] = (float(row[3]), float(row[4]) / 100.0)
    if path is None:
        _table = t
    return t


def _atom(sym, a, table):
    if sym == "D":
        sym, a = "H", 2
    elif sym == "T":
        sym, a = "H", 3
    if sym not in table:
        raise IsotopeError("unknown element '%s'" % sym)
    if a is not None and a not in table[sym]:
        raise IsotopeError("no isotope %d%s in the table" % (a, sym))
    return sym, a


def _add(d, key, n):
    d[key] = d.get(key, 0) + n


def _match(s, i):
    """Index of the bracket closing the one at s[i], or -1."""
    pairs = {"(": ")", "[": "]", "{": "}"}
    stack = []
    for j in range(i, len(s)):
        if s[j] in pairs:
            stack.append(pairs[s[j]])
        elif s[j] in ")]}":
            if not stack or stack.pop() != s[j]:
                return -1
            if not stack:
                return j
    return -1


def _count(s, i):
    m = re.compile(r"\d+").match(s, i)
    return (int(m.group()), m.end()) if m else (1, i)


def _parse(s, table):
    """Atoms of a formula without charge: {(symbol, A or None): count}."""
    out = {}
    i = 0
    n = len(s)
    first = True
    while i < n:
        c = s[i]
        if c.isspace():
            i += 1
            continue
        if c in ".·*":
            # hydrate: "CuSO4.5H2O"; the multiplier belongs to the whole rest
            k, i = _count(s, i + 1)
            sub = _parse(s[i:], table)
            for key, v in sub.items():
                _add(out, key, v * k)
            return out
        m = re.compile(r"\[(\d+)([A-Z][a-z]?)\]").match(s, i)
        if m:
            key = _atom(m.group(2), int(m.group(1)), table)
            k, i = _count(s, m.end())
            _add(out, key, k)
        elif c in "([{":
            j = _match(s, i)
            if j < 0:
                raise IsotopeError("brackets do not match")
            sub = _parse(s[i + 1:j], table)
            k, i = _count(s, j + 1)
            for key, v in sub.items():
                _add(out, key, v * k)
        elif c.isdigit() or c.isalpha():
            m = re.compile(r"(\d+)?([A-Z][a-z]?)").match(s, i)
            if not m or (m.group(1) and not first and s[i - 1] not in "(["):
                raise IsotopeError("cannot read the formula at '%s'" % s[i:i + 6])
            sym = m.group(2)
            a = int(m.group(1)) if m.group(1) else None
            try:
                key = _atom(sym, a, table)
            except IsotopeError:
                # two-letter symbol that is not an element: try one letter
                if len(sym) == 2 and sym[0] in table and not a:
                    key = _atom(sym[0], None, table)
                    k, i = _count(s, m.start(2) + 1)
                    _add(out, key, k)
                    first = False
                    continue
                raise
            k, i = _count(s, m.end())
            _add(out, key, k)
        else:
            raise IsotopeError("cannot read the formula at '%s'" % s[i:i + 6])
        first = False
    return out


_CHARGE = re.compile(r"^(.*?)(?:\s*\^\s*(\d*)([+-])|\s+(\d+)([+-])|\((\d*)([+-])\)|([+-]))\s*$")


def parse_formula(text, table=None):
    """(atoms, charge) of a formula string."""
    table = table or load_table()
    s = text.strip()
    if not s:
        raise IsotopeError("empty formula")
    charge = 0
    if s[0] == "[":
        j = _match(s, 0)
        tail = s[j + 1:].strip() if j > 0 else None
        if j > 0 and re.match(r"^(\^?\d*[+-]|\(\d*[+-]\))?$", tail or ""):
            s = s[1:j] + (" " + tail if tail else "")
    m = _CHARGE.match(s)
    if m:
        body = m.group(1)
        digits = m.group(2) or m.group(4) or m.group(6)
        sign = m.group(3) or m.group(5) or m.group(7) or m.group(8)
        charge = (int(digits) if digits else 1) * (1 if sign == "+" else -1)
        s = body
    atoms = _parse(s, table)
    if not atoms:
        raise IsotopeError("no atoms in the formula")
    return atoms, charge


def parse_adducts(text):
    """[(ion formula, charge of one, count)] from 'H,Na', '-H', '2H', '+NH4'."""
    out = []
    for tok in re.split(r"[,\s]+", (text or "").strip()):
        if not tok:
            continue
        m = re.match(r"^([+-]?)(\d*)(.+)$", tok)
        sign = -1 if m.group(1) == "-" else 1
        name = m.group(3)
        if name not in ADDUCT_IONS:
            raise IsotopeError("unknown adduct '%s' (known: %s)" %
                               (name, ", ".join(sorted(ADDUCT_IONS))))
        f, q = ADDUCT_IONS[name]
        out.append((f, q * sign, sign * (int(m.group(2)) if m.group(2) else 1)))
    return out


def _merge(peaks, tol):
    """Centroid peaks that fall into the same cell of width tol (0: equal masses)."""
    cells = {}
    for m, p in peaks:
        k = round(m / tol) if tol > 0 else round(m * 1e8)
        c = cells.get(k)
        if c is None:
            cells[k] = [p, p * m]
        else:
            c[0] += p
            c[1] += p * m
    return [(c[1] / c[0], c[0]) for _, c in sorted(cells.items()) if c[0] > 0]


def _convolve(a, b, tol, floor):
    cells = {}
    for ma, pa in a:
        for mb, pb in b:
            p = pa * pb
            if p < floor:
                continue
            m = ma + mb
            k = round(m / tol) if tol > 0 else round(m * 1e8)
            c = cells.get(k)
            if c is None:
                cells[k] = [p, p * m]
            else:
                c[0] += p
                c[1] += p * m
    return [(c[1] / c[0], c[0]) for _, c in sorted(cells.items())]


def _power(dist, n, tol, floor):
    result = [(0.0, 1.0)]
    base = dist
    while n:
        if n & 1:
            result = _convolve(result, base, tol, floor)
        n >>= 1
        if n:
            base = _convolve(base, base, tol, floor)
    return result


def element_distribution(sym, a, table):
    iso = table[sym]
    if a is not None:
        return [(iso[a][0], 1.0)]
    nat = [(m, f) for m, f in iso.values() if f > 0]
    if not nat:
        raise IsotopeError("%s has no natural isotopic composition; name an isotope "
                           "(e.g. 99%s)" % (sym, sym))
    tot = sum(f for _, f in nat)
    return sorted((m, f / tot) for m, f in nat)


def pattern(atoms, charge=0, resolution=10000.0, min_percent=1e-3, exact=False,
            table=None):
    """Peaks [(mass u, probability)] of the atoms, sorted by mass.

    resolution R: sticks closer than mass / R are one peak.  exact: nothing is
    merged except equal masses (small formulas only).
    """
    table = table or load_table()
    mono = sum(n * min(m for m, f in element_distribution(s, a, table))
               for (s, a), n in atoms.items())
    tol = 0.0 if exact or not resolution else mono / resolution / 10.0
    floor = 1e-16 if exact else 1e-14
    peaks = [(0.0, 1.0)]
    for (sym, a), n in sorted(atoms.items(), key=lambda kv: -kv[1]):
        part = _power(element_distribution(sym, a, table), n, tol, floor)
        peaks = _convolve(peaks, part, tol, floor)
    peaks = [(m - charge * ELECTRON_MASS, p) for m, p in peaks]
    if not exact and resolution:
        peaks = _final_merge(peaks, resolution)
    top = max(p for _, p in peaks)
    return [(m, p) for m, p in peaks if p >= top * min_percent / 100.0]


def _final_merge(peaks, resolution):
    out = []
    group = []
    for m, p in sorted(peaks):
        if group and m - group[0][0] > abs(group[0][0]) / resolution:
            out.append(group)
            group = []
        group.append((m, p))
    if group:
        out.append(group)
    res = []
    for g in out:
        tot = sum(p for _, p in g)
        res.append((sum(m * p for m, p in g) / tot, tot))
    return res


def average_mass(atoms, table=None):
    table = table or load_table()
    tot = 0.0
    for (s, a), n in atoms.items():
        d = element_distribution(s, a, table)
        tot += n * sum(m * p for m, p in d)
    return tot


def combine(formula, charge=0, adduct="", resolution=10000.0, min_percent=1e-3,
            exact=False):
    """Everything the command line and the panel show, as a dict."""
    table = load_table()
    atoms, fcharge = parse_formula(formula, table)
    total = dict(atoms)
    z = fcharge + charge
    for ion, q, count in parse_adducts(adduct):
        sub, _ = parse_formula(ion, table)
        for key, n in sub.items():
            _add(total, key, n * count)
        z += q * abs(count)
    for key in [k for k, v in total.items() if v == 0]:
        del total[key]
    if any(v < 0 for v in total.values()):
        raise IsotopeError("the adduct removes more atoms than the formula has")
    if not total:
        raise IsotopeError("no atoms left")
    peaks = pattern(total, z, resolution, min_percent, exact, table)
    top = max(p for _, p in peaks)
    zz = abs(z) if z else 1
    rows = [{"mass": m, "mz": m / zz, "intensity": 100.0 * p / top} for m, p in peaks]
    main = max(rows, key=lambda r: r["intensity"])
    lightest = sum(n * min(m for m, f in element_distribution(s, a, table))
                   for (s, a), n in total.items()) - z * ELECTRON_MASS
    hill = hill_formula(total)
    return {"formula": hill, "charge": z, "atoms": {atom_name(k): v for k, v in total.items()},
            "monoisotopic_mass": lightest, "monoisotopic_mz": lightest / zz,
            "most_abundant_mz": main["mz"], "average_mass": average_mass(total, table) - z * ELECTRON_MASS,
            "resolution": resolution, "peaks": rows}


def atom_name(key):
    s, a = key
    return "%d%s" % (a, s) if a else s


def hill_formula(atoms):
    carbon = any(k[0] == "C" for k in atoms)

    def order(k):
        first = 0 if k[0] == "C" and carbon else 1 if k[0] == "H" and carbon else 2
        return (first, k[0], k[1] or 0)

    def label(k):
        return ("[%d%s]" % (k[1], k[0])) if k[1] else k[0]
    return "".join(label(k) + (str(atoms[k]) if atoms[k] > 1 else "")
                   for k in sorted(atoms, key=order))


def envelope(peaks, fwhm, points_per_fwhm=10, limit=20000):
    """[(x, y)] sum of Gaussians of the sticks, highest point 100."""
    if fwhm <= 0 or not peaks:
        return []
    sigma = fwhm / (2.0 * math.sqrt(2.0 * math.log(2.0)))
    lo = min(p["mz"] for p in peaks) - 4 * sigma
    hi = max(p["mz"] for p in peaks) + 4 * sigma
    step = max(fwhm / points_per_fwhm, (hi - lo) / limit)
    xs = [lo + i * step for i in range(int((hi - lo) / step) + 1)]
    ys = []
    for x in xs:
        ys.append(sum(p["intensity"] * math.exp(-0.5 * ((x - p["mz"]) / sigma) ** 2)
                      for p in peaks if abs(x - p["mz"]) < 6 * sigma))
    top = max(ys) or 1.0
    return [(x, 100.0 * y / top) for x, y in zip(xs, ys)]


def main(argv=None):
    ap = argparse.ArgumentParser(prog="ecce-isotopes", description=__doc__.split("\n")[0])
    ap.add_argument("formula")
    ap.add_argument("--charge", type=int, default=0, help="added to a charge in the formula")
    ap.add_argument("--adduct", default="", help="e.g. H, Na, -H, 2H, H,Na")
    ap.add_argument("--resolution", type=float, default=10000.0,
                    help="resolving power R; sticks closer than m/R merge (0: exact masses)")
    ap.add_argument("--min-intensity", type=float, default=1e-3,
                    help="drop sticks below this percent of the highest")
    ap.add_argument("--fwhm", type=float, default=0.0, help="Gaussian width (Da) of the envelope")
    ap.add_argument("--sigma", type=float, default=0.0, help="the same as a standard deviation")
    ap.add_argument("--csv", help="write m/z and intensity to this file")
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args(argv)
    try:
        r = combine(a.formula, a.charge, a.adduct, a.resolution, a.min_intensity)
    except IsotopeError as e:
        if a.json:
            print(json.dumps({"error": str(e)}))
        else:
            print("ecce-isotopes: %s" % e, file=sys.stderr)
        return 2
    fwhm = a.fwhm or a.sigma * 2.0 * math.sqrt(2.0 * math.log(2.0))
    env = envelope(r["peaks"], fwhm)
    if a.csv:
        with open(a.csv, "w") as f:
            f.write("m/z,relative intensity (%)\n")
            for p in r["peaks"]:
                f.write("%.6f,%.5f\n" % (p["mz"], p["intensity"]))
    if a.json:
        r["fwhm"] = fwhm
        r["envelope_mz"] = [x for x, _ in env]
        r["envelope_intensity"] = [y for _, y in env]
        print(json.dumps(r))
        return 0
    z = r["charge"]
    print("%s  charge %+d" % (r["formula"], z) if z else r["formula"])
    print("monoisotopic %s %.5f   average mass %.4f" %
          ("m/z" if z else "mass", r["monoisotopic_mz"], r["average_mass"]))
    print("%-14s %s" % ("m/z" if z else "mass", "relative intensity (%)"))
    for p in r["peaks"]:
        print("%-14.5f %.3f" % (p["mz"], p["intensity"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
