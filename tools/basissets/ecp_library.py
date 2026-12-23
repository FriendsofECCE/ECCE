#!/usr/bin/env python3
"""Compare the effective core potentials of the library with the Basis Set Exchange.

    ecp_library.py compare BSEDIR            table: every .POT, element, channel
    ecp_library.py lower NAME...             correct .POT files whose potentials
                                             stand one angular momentum too high

BSEDIR holds one JSON file per set, as
https://www.basissetexchange.org/api/basis/NAME/format/json/ sends it, with the
spaces of the name as "_" (lanl2dz_ecp.json).
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIBRARY = os.path.join(HERE, "..", "..", "data", "admin", "basissets")
SHELL = "spdfghi"

SYMBOLS = ("X H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn "
           "Fe Co Ni Cu Zn Ga Ge As Se Br Kr Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd "
           "In Sn Sb Te I Xe Cs Ba La Ce Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm Yb Lu "
           "Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn Fr Ra Ac Th Pa U Np Pu "
           "Am Cm Bk Cf Es Fm Md No Lr Rf Db Sg Bh Hs Mt Ds Rg Cn Nh Fl Mc Lv "
           "Ts Og").split()

#  .POT -> the set of the BSE it is a copy of.  "~" marks a set the BSE does
#  not have under this name; the nearest one is only a help for reading.
BSE_NAME = {
    "CEP-4G": "~sbkjc-ecp", "CEP-31G": "~sbkjc-ecp", "CEP-121G": "~sbkjc-ecp",
    "CRENBL": "crenbl_ecp", "CRENBS": "crenbs_ecp",
    "HAY-WADT2": "~lanl2dz_ecp", "LANL2MB": "~lanl2dz_ecp",
    "LANL2DZ": "lanl2dz_ecp", "lanl08": "lanl08", "LANL2TZ": "lanl2tz",
    "LANL2TZ+": "lanl2tz+", "LANL2TZF": "lanl2tz(f)",
    "modified-lanl2dz": "modified-lanl2dz",
    "SBKJC": "sbkjc-ecp", "STUTTGART_RLC": "stuttgart_rlc_ecp",
    "STUTTGART_RSC97": "stuttgart_rsc_1997_ecp",
    "STUTTGART_RSC": "stuttgart_rsc_segmented_+_ecp",
    "STUTTGART-MCDHF-RSC": "~stuttgart_rsc_1997_ecp",
    "SDB_RLC": "~stuttgart_rlc_ecp", "SDD": "~stuttgart_rsc_1997_ecp",
    "vdzp": "grimme_vdzp",
}


def bse_name(stem):
    return "def2-ecp" if "def2" in stem.lower() else BSE_NAME[stem]


def read_pot(path):
    """{symbol: {"ncore", "lmax", "channels": [(l, label, rows)]}}, in file order."""
    atoms, channel, left = {}, None, 0
    for number, line in enumerate(open(path), 1):
        words = line.split()
        if not words:
            continue
        if words[0].startswith("atom="):
            head = dict(w.split("=") for w in words)
            if head["atom"] in atoms:
                raise ValueError("%s:%d: %s twice" % (path, number, head["atom"]))
            atom = {"ncore": int(head["ncore"]), "lmax": int(head["lmax"]),
                    "channels": []}
            atoms[head["atom"]] = atom
        elif words[0].startswith("ecp_potential"):
            if left:
                raise ValueError("%s:%d: %d rows missing" % (path, number, left))
            part = dict(p.split("=") for w in words for p in w.split("%") if "=" in p)
            channel = (int(part["l"]), part["shell"], [])
            left = int(part["num_exponents"])
            atom["channels"].append(channel)
        else:
            r, exponent, coefficient = words
            channel[2].append((int(float(r)), float(exponent), float(coefficient)))
            left -= 1
    if left:
        raise ValueError("%s: rows missing at the end" % path)
    return atoms


def read_bse(path):
    atoms = {}
    for z, element in json.load(open(path))["elements"].items():
        potentials = element.get("ecp_potentials")
        if not potentials:
            continue
        lmax = max(p["angular_momentum"][0] for p in potentials)
        channels = []
        for p in sorted(potentials, key=lambda p: (p["angular_momentum"][0] != lmax,
                                                   p["angular_momentum"][0])):
            l = p["angular_momentum"][0]
            rows = [(int(r), float(g), float(c)) for r, g, c in
                    zip(p["r_exponents"], p["gaussian_exponents"], p["coefficients"][0])]
            channels.append((l, label(l, lmax), rows))
        atoms[SYMBOLS[int(z)]] = {"ncore": element["ecp_electrons"], "lmax": lmax,
                                  "channels": channels}
    return atoms


def label(l, lmax):
    return SHELL[l] if l == lmax else "%s-%s" % (SHELL[l], SHELL[lmax])


def structure_faults(atom):
    """What is wrong with one element's potential as such, [] if nothing."""
    faults = []
    lmax, channels = atom["lmax"], atom["channels"]
    if [c[0] for c in channels] != [lmax] + list(range(lmax)):
        faults.append("channels are l=%s, not the local one (l=%d) and 0 to %d"
                      % (",".join(str(c[0]) for c in channels), lmax, lmax - 1))
    for l, name, rows in channels:
        if name.lower() != label(l, lmax):
            faults.append("l=%d is called %s" % (l, name))
    if not channels[0][2]:
        faults.append("the local channel (l=%d) is empty" % lmax)
    return faults


def shifted(atom):
    """True for the potential one angular momentum too high: empty local part,
    everything behind it moved up by one."""
    return not atom["channels"][0][2] and len(atom["channels"]) == atom["lmax"] + 1


def same_rows(a, b):
    a, b = sorted(a), sorted(b)
    return len(a) == len(b) and all(
        x[0] == y[0] and abs(x[1] - y[1]) <= 1e-7 * abs(y[1])
        and abs(x[2] - y[2]) <= 1e-6 * max(abs(y[2]), 1e-6) for x, y in zip(a, b))


def differences(ours, theirs):
    """One element of the library against the BSE's."""
    out = []
    if ours["ncore"] != theirs["ncore"]:
        out.append("ncore %d, BSE %d" % (ours["ncore"], theirs["ncore"]))
    if shifted(ours) and theirs["lmax"] == ours["lmax"] - 1:
        #  ours: empty, then what is really local, s, p, ...
        moved = [same_rows(o[2], t[2]) for o, t in
                 zip(ours["channels"][1:], theirs["channels"])]
        if all(moved):
            return out + ["shifted up by one l"]
    if ours["lmax"] != theirs["lmax"]:
        return out + ["lmax %d, BSE %d" % (ours["lmax"], theirs["lmax"])]
    mine = {c[0]: c[2] for c in ours["channels"]}
    for l, name, rows in theirs["channels"]:
        have = mine.get(l)
        if have is None:
            out.append("%s missing" % name)
        elif not same_rows(have, rows):
            if len(have) != len(rows):
                out.append("%s: %d rows, BSE %d" % (name, len(have), len(rows)))
            else:
                out += ["%s: %s, BSE %s" % (name, h, r) for h, r in
                        zip(sorted(have), sorted(rows)) if not same_rows([h], [r])]
    return out


def compare(directory):
    for name in sorted(os.listdir(LIBRARY)):
        if not name.endswith(".POT"):
            continue
        stem = name[:-4]
        source = bse_name(stem)
        ours = read_pot(os.path.join(LIBRARY, name))
        theirs = read_bse(os.path.join(directory, source.strip("~") + ".json"))
        by_fault = {}
        for symbol, atom in ours.items():
            faults = structure_faults(atom)
            if symbol in theirs:
                faults = differences(atom, theirs[symbol]) + [
                    f for f in structure_faults(atom)
                    if f not in structure_faults(theirs[symbol])]
            for fault in faults:
                by_fault.setdefault(fault, []).append(symbol)
        print("%s (%d elements) against %s" % (name, len(ours), source))
        for fault, symbols in by_fault.items():
            print("    %-3d %s: %s" % (len(symbols), fault, " ".join(symbols)))
        for title, symbols in (("only in the library", set(ours) - set(theirs)),
                               ("only in the BSE", set(theirs) - set(ours))):
            if symbols:
                print("    %-3d %s: %s" % (len(symbols), title, " ".join(
                    sorted(symbols, key=SYMBOLS.index))))


def lower(path):
    """Move the channels of the shifted elements down by one l.  The numbers stay
    as they are; `compare` shows afterwards that they are the BSE's."""
    atoms, out, shift = read_pot(path), [], False
    for line in open(path):
        if line.startswith("atom="):
            symbol = line.split()[0][5:]
            shift = shifted(atoms[symbol])
            if shift:
                lmax = atoms[symbol]["lmax"] - 1
                line = "atom=%s ncore=%d lmax=%d\n" % (
                    symbol, atoms[symbol]["ncore"], lmax)
                left = [lmax] + list(range(lmax))
        elif shift and line.startswith("ecp_potential"):
            rows = int(line.rsplit("=", 1)[1])
            if not rows:
                continue
            l = left.pop(0)
            line = ("ecp_potential%%l=%d%%shell=%s potential%%num_exponents=%d\n"
                    % (l, label(l, lmax), rows))
        out.append(line)
    with open(path, "w", newline="\n") as file:
        file.writelines(out)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "compare":
        compare(sys.argv[2])
    elif len(sys.argv) > 2 and sys.argv[1] == "lower":
        for stem in sys.argv[2:]:
            lower(os.path.join(LIBRARY, stem + ".POT"))
    else:
        sys.exit(__doc__)
