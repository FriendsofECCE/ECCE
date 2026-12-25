#!/usr/bin/env python3
# SPDX-License-Identifier: ECL-2.0
"""Writes data.inc: the published numbers GFN2-xTB needs, H to Rn.

    extract_data.py TABLES > data.inc

TABLES holds dxtb/, tad-dftd4/ and tad-mctc/, the sources of these three
packages (Apache-2.0) at the commits third_party/README.md names.  The files are
read as text: nothing of them is imported or run.
"""
import ast
import math
import re
import struct
import sys
import tomllib

BOHR = 1.8897259492972167  # per angstrom, as GFN2-xTB's reference program has it
SYMBOLS = ("H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn Fe Co Ni Cu Zn Ga Ge As Se "
           "Br Kr Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn Sb Te I Xe Cs Ba La Ce Pr Nd Pm Sm Eu Gd Tb Dy "
           "Ho Er Tm Yb Lu Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn").split()
DXTB = sys.argv[1] + "/dxtb/src/dxtb/_src/"
D4 = sys.argv[1] + "/tad-dftd4/src/tad_dftd4/"
MCTC = sys.argv[1] + "/tad-mctc/src/tad_mctc/data/"


def tables(path):
    """The literal lists a Python file assigns to names, also inside functions."""
    out = {}
    for node in ast.walk(ast.parse(open(path, encoding="utf-8").read())):
        if isinstance(node, ast.Assign) and isinstance(node.targets[0], ast.Name):
            value = node.value
            if isinstance(value, ast.Call) and value.args:
                value = value.args[0]  # torch.tensor([...])
            try:
                out[node.targets[0].id] = ast.literal_eval(value)
            except ValueError:
                pass
    return out


def npy(path):
    """Shape and numbers of a little-endian, C-ordered array of doubles."""
    raw = open(path, "rb").read()
    if raw[:6] != b"\x93NUMPY" or raw[6] != 1:
        sys.exit(path + ": not a version 1 .npy file")
    size = struct.unpack_from("<H", raw, 8)[0]
    head = ast.literal_eval(raw[10:10 + size].decode("latin-1").strip())
    if head["descr"] != "<f8" or head["fortran_order"]:
        sys.exit(path + ": not C-ordered little-endian doubles")
    return head["shape"], struct.unpack_from("<%dd" % math.prod(head["shape"]), raw, 10 + size)


def row(v):
    return "{" + ", ".join(repr(x) for x in v) + "}"


elements = tomllib.load(open(DXTB + "param/gfn2/gfn2-xtb.toml", "rb"))["element"]
d4 = tables(D4 + "reference/d4/params.py")
d4.update(tables(D4 + "reference/d4/charge_gfn2.py"))
r4r2 = tables(D4 + "data/r4r2.py")["_r4_over_r2"]
hardness = [0.0] + tables(MCTC + "hardness.py")["_GAM"]
if hardness[1] == 0:
    hardness = hardness[1:]
radii = tables(MCTC + "radii.py")
zeff = tables(MCTC + "zeff.py")["_ZEFF"]
for table in (hardness, r4r2, radii["_ATOMIC"], radii["_COV_2009"], zeff):
    if len(table) < 87 or table[0]:
        sys.exit("extract_data.py: a table does not start at the dummy element or ends before Rn")

print("""// SPDX-License-Identifier: ECL-2.0 AND Apache-2.0
// Written by extract_data.py from the tables of dxtb, tad-dftd4 and tad-mctc
// (Grimme group, Apache-2.0; see third_party/README.md): numbers only.""")
print("static const Element kElements[] = {")
shells = set()
for z, symbol in enumerate(SYMBOLS, 1):
    p = elements[symbol]
    n = [int(s[0]) for s in p["shells"]]
    l = ["spd".index(s[1]) for s in p["shells"]]
    shells.update(zip(n, l, p["ngauss"]))
    nref = sum(1 for k in d4["refc"][z] if k)
    print("  {%d, %d, %s, %s, %s, // %s" % (z, len(n), row(n), row(l), row(p["ngauss"]), symbol))
    print("   %s," % ", ".join(row(p[k]) for k in ("levels", "slater")))
    print("   %s," % ", ".join(row(p[k]) for k in ("kcn", "shpoly", "lgam", "refocc")))
    print("   " + ", ".join(repr(p[k]) for k in ("gam", "gam3", "dkernel", "qkernel", "arep", "zeff", "en",
                                                 "mprad", "mpvcn")) + ",")
    print("   " + ", ".join(map(repr, (radii["_ATOMIC"][z] * BOHR, radii["_COV_2009"][z] * BOHR * 4 / 3,
                                       hardness[z], math.sqrt(0.5 * r4r2[z] * math.sqrt(z)), float(zeff[z])))) + ",")
    print("   %d," % nref)
    for name in ("refq", "refh", "refcovcn", "refscount", "refascale", "refc", "refsys"):
        print("   %s, // %s" % (row(d4[name][z][:nref]), name))
    print("   {" + ",\n    ".join(row(d4["refalpha"][z][r]) for r in range(nref)) + "}},")
print("};")
print("// The molecules whose share is taken off a reference polarisability, by reference system.")
print("static const double kSecScale[] = %s;" % row(v[0] for v in d4["secscale"]))
print("static const double kSecAlpha[][23] = {\n  " + ",\n  ".join(map(row, d4["secalpha"])) + "};")
print("// n, l, number of Gaussians, exponents for zeta = 1, coefficients of normalised Gaussians")
print("static const StoExpansion kSto[] = {")
for n, l, count in sorted(shells):
    shape, v = npy(DXTB + "basis/sto-ng/sto-%dg.npy" % count)
    # Rows: 1s-5s, 2p-5p, 3d-5d, 4f, 5f, 5g, then 6s and 6p in the longest one.
    kind = 15 + l if n == 6 else n - 1 + (0, 4, 7)[l]
    if kind >= shape[1] or shape[2] != count:
        sys.exit("extract_data.py: no expansion for a shell")
    at = kind * count
    second = shape[1] * count + at
    print("  {%d, %d, %d, %s, %s}," % (n, l, count, row(v[second:second + count]), row(v[at:at + count])))
print("};")
