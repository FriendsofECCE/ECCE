#!/usr/bin/env python3
"""Compare every basis set of the library with the Basis Set Exchange (#152).

    compare_bse.py BSEDIR [--name NAME] [--element X] [--json FILE] [--nearest]

BSEDIR holds one JSON file per set as the BSE sends it, named by its key with
"/" as "_sl_" and "*" as "_st_".  bse_names.json says which set of the BSE an
ECCE name is; "~" marks a set that is only near, so its differences are no fault;
"<" marks a part (polarization, diffuse): each of its functions must be in that set.
--nearest looks for the best counterpart of the names that have none.

Classes per element:
  identical   the same numbers
  rounded     relative difference below 1e-4, or within the last digit written
  same span   other contractions of the same functions, or the same potential
              with another local part: the same energy
  DIFFERENT   anything else
Normalisation, order and sign of a contraction do not count, nor does a
function written twice.
"""
import argparse
import json
import math
import os
import sys

from ecp_library import LIBRARY, SYMBOLS

HERE = os.path.dirname(os.path.abspath(__file__))
TYPES = ("pople", "other_segmented", "correlation_consistent",
         "other_generally_contracted", "ECPOrbital", "DFTOrbital",
         "polarization", "diffuse", "rydberg", "ecp", "Charge", "Exchange")
L = "SPDFGHIKLM"
RELATIVE = 1e-4
SPAN = 1e-6                       # norm squared of what the other set lacks


class Number(float):
    """A value that remembers the size of its last written digit."""
    def __new__(cls, text):
        text = str(text).upper().replace("D", "E")
        self = super().__new__(cls, text)
        mantissa, _, power = text.partition("E")
        decimals = len(mantissa.partition(".")[2])
        self.unit = 10.0 ** (int(power or 0) - decimals)
        self.text = text
        return self


def grade(a, b):
    """0 the same, 1 rounding, 2 different."""
    if a == b:
        return 0
    gap, size = abs(a - b), max(abs(a), abs(b))
    if gap <= RELATIVE * size:
        return 1
    unit = max(getattr(a, "unit", 0), getattr(b, "unit", 0))
    #  A short number may hide a real change, so the last digit counts only
    #  where it is a small part of the value or of the contraction.
    return 1 if gap <= 1.01 * unit and (gap <= 1e-2 * size or gap <= 1e-5) else 2


# ---- reading -------------------------------------------------------------

def add_shell(atom, letters, exponents, columns):
    for l, column in zip(letters, columns):
        rows = [(e, c) for e, c in zip(exponents, column) if c != 0]
        if rows:
            atom.setdefault(l, []).append(rows)


def read_bas(path):
    """{symbol: {l: [[(exponent, coefficient)]]}}"""
    atoms, atom, shell, rows, left = {}, None, None, [], 0
    for line in open(path, errors="replace"):
        words = line.partition("!")[0].split()
        if not words or words[0].startswith("#"):
            continue
        if words[0].startswith("atom="):
            atom = atoms.setdefault(words[0][5:].capitalize(), {})
        elif words[0] == "contraction":
            head = dict(w.split("=") for w in words[1:])
            shell, left, rows = head["shell"], int(head["num_primitives"]), []
        elif left:
            rows.append([Number(w) for w in words])
            left -= 1
            if not left:
                columns = list(zip(*rows))
                if len(shell) == 1:          # a few heads give the letter once
                    shell *= len(columns) - 1
                add_shell(atom, [L.index(s) for s in shell], columns[0], columns[1:])
    return {s: a for s, a in atoms.items() if a}


def clean_ecp(ncore, channels):
    """(ncore, local l, {l: sorted terms}); a term of zero strength says nothing."""
    return (ncore, max(channels), {
        l: sorted([(r, e, c) for r, e, c in rows if c != 0], key=lambda t: (t[0], t[1]))
        for l, rows in channels.items()})


def read_pot(path):
    atoms, name, channels, ncore, rows = {}, None, {}, 0, None
    for line in open(path):
        words = line.split()
        if not words:
            continue
        if words[0].startswith("atom="):
            if name:
                atoms[name] = clean_ecp(ncore, channels)
            head = dict(w.split("=") for w in words)
            name, ncore, channels = head["atom"].capitalize(), int(head["ncore"]), {}
        elif words[0].startswith("ecp_potential"):
            part = dict(p.split("=") for w in words for p in w.split("%") if "=" in p)
            rows = channels.setdefault(int(part["l"]), [])
        else:
            rows.append((int(float(words[0])), Number(words[1]), Number(words[2])))
    if name:
        atoms[name] = clean_ecp(ncore, channels)
    return atoms


def read_bse(directory, key):
    path = os.path.join(directory, key.replace("/", "_sl_").replace("*", "_st_") + ".json")
    basis, ecp = {}, {}
    for z, element in json.load(open(path))["elements"].items():
        atom = {}
        for shell in element.get("electron_shells", []):
            ls = shell["angular_momentum"]
            columns = [[Number(c) for c in col] for col in shell["coefficients"]]
            if len(ls) == 1:
                ls = ls * len(columns)
            add_shell(atom, ls, [Number(e) for e in shell["exponents"]], columns)
        if atom:
            basis[SYMBOLS[int(z)]] = atom
        if element.get("ecp_potentials"):
            channels = {}
            for p in element["ecp_potentials"]:
                channels.setdefault(p["angular_momentum"][0], []).extend(
                    (int(r), Number(e), Number(c)) for r, e, c in
                    zip(p["r_exponents"], p["gaussian_exponents"], p["coefficients"][0]))
            ecp[SYMBOLS[int(z)]] = clean_ecp(int(element["ecp_electrons"]), channels)
    return basis, ecp


def library(directory):
    """[(type, name, files, elements offered)]"""
    found = []
    for kind in TYPES:
        name = files = None
        for line in list(open(os.path.join(directory, kind))) + ["name= "]:
            key, _, value = line.partition("=")
            if key == "name":
                if name:
                    found.append((kind, name, files, elements))
                name, files, elements = value.strip(), [], None
            elif key == "files":
                files = value.split()
            elif key == "atoms" and elements is None:
                elements = value.split()
    return found


def read_ecce(directory, files, fitting=()):
    """What the loader gives: the merged file when it is filled, else the parts."""
    parts = [read_bas(os.path.join(directory, f)) for f in files
             if f.endswith(".BAS") and f not in fitting]
    if parts and "-AGG" in files[0] and parts[0]:
        parts = parts[:1]
    basis, ecp = {}, {}
    for part in parts:
        for symbol, atom in part.items():
            for l, functions in atom.items():
                basis.setdefault(symbol, {}).setdefault(l, []).extend(functions)
    for f in files:
        if f.endswith(".POT"):
            ecp.update(read_pot(os.path.join(directory, f)))
    return basis, ecp


# ---- comparing -----------------------------------------------------------

def overlap(l, f, g):
    return sum(c * d * (2 * math.sqrt(a * b) / (a + b)) ** (l + 1.5)
               for a, c in f for b, d in g)


def lacking(l, functions, others):
    """For each function, the part of its norm that `others` cannot describe."""
    others = [(g, math.sqrt(overlap(l, g, g))) for g in others]
    n = len(others)
    chol, pivots = [], []         # rows of the Cholesky factor, dependent ones left out
    for i in range(n):
        row = []
        for k, j in enumerate(pivots):
            s = overlap(l, others[i][0], others[j][0]) / others[i][1] / others[j][1]
            row.append((s - sum(row[m] * chol[k][m] for m in range(k))) / chol[k][k])
        rest = 1 - sum(x * x for x in row)
        if rest > 1e-11:
            chol.append(row + [math.sqrt(rest)])
            pivots.append(i)
    result = []
    for f in functions:
        norm, y = math.sqrt(overlap(l, f, f)), []
        for k, j in enumerate(pivots):
            s = overlap(l, f, others[j][0]) / norm / others[j][1]
            y.append((s - sum(y[m] * chol[k][m] for m in range(k))) / chol[k][k])
        result.append(max(0.0, 1 - sum(x * x for x in y)))
    return result


def same_function(f, g):
    """grade, and the numbers that differ."""
    f, g = sorted(f, reverse=True), sorted(g, reverse=True)
    if len(f) != len(g):
        return 2, ["%d primitives, BSE %d" % (len(f), len(g))]
    worst, notes = 0, []
    big = max(range(len(f)), key=lambda i: abs(f[i][1]))
    ratio = 1.0 if len(f) == 1 else f[big][1] / g[big][1]
    scaled = abs(ratio - 1) > RELATIVE
    for (a, c), (b, d) in zip(f, g):
        mark = grade(a, b)
        if mark == 2:
            notes.append("exponent %s, BSE %s" % (a.text, b.text))
        worst = max(worst, mark)
        if len(f) == 1:
            continue
        if scaled:
            unit, d = max(c.unit, abs(ratio) * d.unit), d * ratio
            gap = abs(c - d)
            mark = 0 if gap < 1e-9 * abs(c) else 1 if (
                gap <= RELATIVE * abs(c) or gap <= 1.01 * unit and
                (gap <= 1e-2 * abs(c) or gap <= 1e-5)) else 2
        else:
            mark = grade(c, d)
        if mark == 2:
            notes.append("coefficient %s, BSE %.8g (exponent %s)" % (c.text, d, a.text))
        worst = max(worst, mark)
    return worst, notes


def distinct(functions):
    seen, out = set(), []
    for f in functions:
        key = tuple(sorted((float(e), float(c) if len(f) > 1 else 1.0) for e, c in f))
        if key not in seen:
            seen.add(key)
            out.append(f)
    return out


def compare_shells(ours, theirs, part=False):
    """(class, [notes], largest lacking norm)"""
    worst, notes, size, spans = 0, [], 0.0, False
    for l in sorted(set(ours) | set(theirs)):
        a, b = distinct(ours.get(l, [])), distinct(theirs.get(l, []))
        pairs = sorted(((abs(overlap(l, f, g)) /
                         math.sqrt(overlap(l, f, f) * overlap(l, g, g)), i, j)
                        for i, f in enumerate(a) for j, g in enumerate(b)), reverse=True)
        left, right, here, text = set(range(len(a))), set(range(len(b))), 0, []
        for s, i, j in pairs:
            if i in left and j in right and s > 0.9:
                left.discard(i)
                right.discard(j)
                mark, why = same_function(a[i], b[j])
                here = max(here, mark)
                text += why
        if part:
            right = set()
        if left or right:
            here = 2
        if here < 2:
            worst = max(worst, here)
            continue
        only = lacking(l, a, b) if b else [1.0] * len(a)
        missing = [0.0] if part else \
            lacking(l, b, a) if a else [1.0] * len(b)
        if max(only + missing) < SPAN:
            spans = True
            continue
        worst, size = 2, max([size] + only + missing)
        notes.append("%s: %d functions, BSE %d; lacks %.1e, extra %.1e%s" % (
            L[l], len(a), len(b), max(missing or [0]), max(only or [0]),
            "; " + "; ".join(text[:4]) if text else ""))
        for label, which, functions in (("only here", left, a), ("only in BSE", right, b)):
            if which:
                notes.append("   %s %s: %s" % (L[l], label, ", ".join(
                    "%s(%d)" % (max(functions[i], key=lambda r: abs(r[1]))[0].text,
                                len(functions[i])) for i in sorted(which))))
    name = "DIFFERENT" if worst == 2 else "same span" if spans else \
        ("identical", "rounded")[worst]
    return name, notes, size


def potential(ecp, l):
    """What acts on l, {(r power, exponent): coefficient}: the local part added."""
    total = {}
    for part in {l, ecp[1]} if l < ecp[1] else {ecp[1]}:
        for r, e, c in ecp[2].get(part, []):
            total[r, float(e)] = total.get((r, float(e)), 0.0) + c
    return {k: c for k, c in total.items() if abs(c) > 1e-6}


def agree(a, b):
    a, b = sorted(a.items()), sorted(b.items())
    return len(a) == len(b) and all(
        p[0] == q[0] and grade(p[1], q[1]) < 2 and grade(c, d) < 2
        for (p, c), (q, d) in zip(a, b))


def compare_ecp(ours, theirs):
    if ours is None or theirs is None:
        return ("identical", []) if ours is theirs else (
            "DIFFERENT", ["ECP only in %s" % ("BSE" if ours is None else "ECCE")])
    worst, notes = 0, []
    if ours[0] != theirs[0]:
        notes.append("ECP core %d electrons, BSE %d" % (ours[0], theirs[0]))
    if ours[1] != theirs[1]:
        notes.append("ECP local l=%d, BSE l=%d" % (ours[1], theirs[1]))
    for l in sorted(set(ours[2]) | set(theirs[2])):
        a, b = ours[2].get(l, []), theirs[2].get(l, [])
        if len(a) != len(b):
            notes.append("ECP l=%d: %d terms, BSE %d" % (l, len(a), len(b)))
            continue
        for x, y in zip(a, b):
            if x[0] != y[0]:
                notes.append("ECP l=%d: r power %d, BSE %d" % (l, x[0], y[0]))
            for what, p, q in (("exponent", x[1], y[1]), ("coefficient", x[2], y[2])):
                mark = grade(p, q)
                worst = max(worst, mark)
                if mark == 2:
                    notes.append("ECP l=%d %s %s, BSE %s" % (l, what, p.text, q.text))
    if notes and ours[0] == theirs[0]:
        #  The same potential can be written with another local part.
        top = max(ours[1], theirs[1]) + 1
        wrong = [l for l in range(top + 1) if not agree(potential(ours, l), potential(theirs, l))]
        if not wrong:
            return "same span", []
        if wrong[0] > min(ours[1], theirs[1]):
            return "DIFFERENT", ["ECP the same up to %s, other from %s on" % (
                L[wrong[0] - 1], L[wrong[0]])]
    return "DIFFERENT" if notes else ("identical", "rounded")[worst], notes


def prints(atom):
    """The exponents of an atom or an ECP to four digits, to find a likely counterpart."""
    if isinstance(atom, tuple):
        return {(l, r, "%.3e" % e) for l, rows in atom[2].items() for r, e, c in rows}
    return {(l, "%.3e" % e) for l, fs in atom.items() for f in fs for e, c in f}


ORDER = ("identical", "rounded", "same span", "DIFFERENT")


def compare(ours, theirs, elements, kind, part=False):
    """{element: (class, notes, size)}"""
    result = {}
    basis, ecp = ours
    bbasis, becp = theirs
    have = set(ecp if kind == "ecp" else basis)
    if elements:
        have &= set(elements)
    their = set(becp if kind == "ecp" else bbasis)
    for s in have | their:
        if s not in their:
            result[s] = ("only ECCE", [], 0)
        elif s not in have:
            result[s] = ("only BSE", [], 0)
        else:
            shell = ("identical", [], 0) if kind == "ecp" else \
                compare_shells(basis[s], bbasis[s], part)
            pot = ("identical", []) if part and not ecp else \
                compare_ecp(ecp.get(s), becp.get(s))
            result[s] = (max(shell[0], pot[0], key=ORDER.index), pot[1] + shell[1],
                         max(shell[2], 1.0 if pot[0] == "DIFFERENT" else 0))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("bse")
    parser.add_argument("--library", default=LIBRARY)
    parser.add_argument("--name")
    parser.add_argument("--element")
    parser.add_argument("--json")
    parser.add_argument("--nearest", action="store_true")
    args = parser.parse_args()
    names = json.load(open(os.path.join(HERE, "bse_names.json")))
    keys = sorted(f[:-5].replace("_sl_", "/").replace("_st_", "*")
                  for f in os.listdir(args.bse) if f.endswith(".json"))
    everything = {}
    report, totals = [], {}
    entries = library(args.library)
    fitting = {f for k, _, files, _ in entries if k in ("Charge", "Exchange") for f in files}
    for kind, name, files, elements in entries:
        if args.name and name != args.name:
            continue
        key = names.get(kind, {}).get(name)
        ours = read_ecce(args.library, files,
                         () if kind in ("Charge", "Exchange") else fitting)
        if args.nearest and not key:
            for k in keys:
                if k not in everything:
                    everything[k] = read_bse(args.bse, k)
            scores = []
            for k in keys:
                got = full = 0
                for part, other in zip(ours, everything[k]):
                    for symbol in set(part) & set(other):
                        p, q = prints(part[symbol]), prints(other[symbol])
                        got += len(p & q) / len(p | q)
                        full += p <= q
                if got:
                    scores.append((round(got, 1), full, k))
            scores.sort(reverse=True)
            print("%-14s %-34s %3d elements  %s" % (kind, name, len(ours[0] or ours[1]),
                  "; ".join("%s %.1f, whole %d" % (k, g, n) for g, n, k in scores[:4])))
            continue
        if not key:
            report.append((kind, name, None, {}))
            continue
        result = compare(ours, read_bse(args.bse, key.lstrip("~<")), elements, kind,
                         key[0] == "<")
        report.append((kind, name, key, result))
    if args.nearest:
        return
    print("%-14s %-32s %-28s same round span DIFF ecce  bse" % ("type", "name", "BSE"))
    for kind, name, key, result in report:
        count = [sum(v[0] == c for v in result.values())
                 for c in ORDER + ("only ECCE", "only BSE")]
        print("%-14s %-32s %-28s " % (kind[:14], name, key or "-") +
              " ".join("%4d" % c for c in count))
        if args.name:
            for s in sorted(result, key=SYMBOLS.index):
                if result[s][1] and args.element in (None, s):
                    print("  %s:" % s, "\n      ".join(result[s][1]))
    if args.json:
        json.dump([dict(type=k, name=n, bse=b, elements=r) for k, n, b, r in report],
                  open(args.json, "w"), indent=1)


if __name__ == "__main__":
    main()
