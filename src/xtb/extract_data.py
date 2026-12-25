#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
"""Writes data.inc: the published numbers GFN2-xTB needs, for the elements in ELEMENTS.

    extract_data.py /usr/bin/xtb /usr/share/xtb/param_gfn2-xtb.txt > data.inc

The element parameters come from xtb's own parameter file.  The D4 reference
polarisabilities, the radii and the STO-nG expansions are in no file of an
installed xtb, only as tables in its program; the addresses below are those of
Debian's xtb 6.7.1 for amd64, and the signature check refuses any other build.
Numbers only: no code of xtb, tblite or dftd4 was used.
"""
import re
import struct
import sys

ELEMENTS = [1, 6, 7, 8, 9, 15, 16, 17]
REFN, SIGNATURE = 0x59b800, (2, 1, 3, 4, 5, 7, 5, 4, 2, 1)
D4 = [("refq", 0x599e20), ("refh", 0x59b9e0), ("refcovcn", 0x59d3c0), ("refcn", 0x59eda0),
      ("hcount", 0x5a3b40), ("ascale", 0x5af060)]
REFSYS, ALPHA, SECALPHA, SECSCALE = 0x599120, 0x5b0a40, 0x5984e0, 0x598260
ATOM = [("en", 0x3d4b00), ("r_mantina", 0x3de400), ("r_cov", 0x3d4380), ("hardness", 0x3d7560),
        ("r4r2", 0x3deb80), ("r_aes", 0x4513e0)]

with open(sys.argv[1], "rb") as f:
    exe = f.read()


def get(fmt, off):
    return struct.unpack_from("<" + fmt, exe, off)


def row(v):
    return "{" + ", ".join(repr(x) if isinstance(x, float) else str(x) for x in v) + "}"


if len(exe) < 0x5d6e30 or get("10i", REFN) != SIGNATURE:
    sys.exit("extract_data.py: not the xtb 6.7.1 these addresses belong to")

par, z = {}, None
for line in open(sys.argv[2]):
    m = re.match(r"\$Z=\s*(\d+)", line)
    if m:
        z = int(m.group(1))
        par[z] = {}
    elif z and "=" in line:
        k, v = line.split("=", 1)
        par[z][k.strip()] = v.split()

print("""// SPDX-License-Identifier: LGPL-3.0-or-later
// Written by extract_data.py from xtb 6.7.1 (https://github.com/grimme-lab/xtb,
// Copyright 2017-2023 Sebastian Ehlert and others, LGPL-3.0-or-later): numbers only.
// - element parameters: share/xtb/param_gfn2-xtb.txt; the same values are printed in
//   Tables S48 and S49 of doi 10.1021/acs.jctc.8b01176 (preprint 10.26434/chemrxiv.7246238)
// - D4 reference data: tables in the program; method doi 10.1063/1.5090222
// - radii, electronegativities, hardnesses, r4/r2: tables in the program, from the
//   papers named in data.hpp
// - STO-nG expansions: R. F. Stewart, J. Chem. Phys. 52, 431 (1970)""")
print("static const Element kElements[] = {")
for z in ELEMENTS:
    p = par[z]
    ao = re.findall(r"(\d)([spd])", p["ao"][0])
    f = lambda k: float(p.get(k, ["0"])[0])
    n = get("i", REFN + 4 * (z - 1))[0]
    print("  {%d, %d, %s, %s, %s," % (z, len(ao), row([int(a) for a, _ in ao]),
          row(list(map(float, p["lev"]))), row(list(map(float, p["exp"])))))
    print("   %s, %s, %s," % (row([f("KCN" + l.upper()) for _, l in ao]),
          row([f("POLY" + l.upper()) for _, l in ao]), row([f("LPAR" + l.upper()) for _, l in ao])))
    print("   " + ", ".join(repr(f(k)) for k in ("GAM", "GAM3", "DPOL", "QPOL", "REPA", "REPB")) + ",")
    print("   " + ", ".join(repr(get("d", a + 8 * (z - 1))[0]) for _, a in ATOM) + ",")
    print("   %d," % n)
    for name, a in D4:
        print("   %s, // %s" % (row(get("%dd" % n, a + 56 * (z - 1))), name))
    print("   %s, // reference system" % row(get("%di" % n, REFSYS + 28 * (z - 1))))
    print("   {" + ",\n    ".join(row(get("23d", ALPHA + 1288 * (z - 1) + 184 * r)) for r in range(n)) + "}},")
print("};")
print("// The molecules whose share is taken off a reference polarisability, by reference system.")
print("static const double kSecScale[17] = %s;" % row(get("17d", SECSCALE)))
print("static const double kSecAlpha[17][23] = {\n  " +
      ",\n  ".join(row(get("23d", SECALPHA + 184 * s)) for s in range(17)) + "};")
print("static const double kHardness[17] = %s;" % row(get("17d", dict(ATOM)["hardness"])))
print("// n, l, number of Gaussians, exponents for zeta = 1, coefficients of normalised Gaussians")
print("static const StoExpansion kSto[] = {")
for n, l, m, e, c in ((1, 0, 3, 0x557a80, 0x557060), (2, 0, 4, 0x5578c0, 0x556ea0),
                      (3, 0, 4, 0x5578e0, 0x556ec0), (2, 1, 4, 0x557940, 0x556f20),
                      (3, 1, 4, 0x557960, 0x556f40), (3, 2, 3, 0x557b58, 0x557138)):
    print("  {%d, %d, %d, %s, %s}," % (n, l, m, row(get("%dd" % m, e)), row(get("%dd" % m, c))))
print("};")
