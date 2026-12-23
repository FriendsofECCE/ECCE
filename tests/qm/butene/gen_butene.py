#!/usr/bin/env python3
"""Inputs for the 2-butene rotation barrier (#1198): trans-2-butene, planar and
with one CH3-CH= half turned 90 degrees about C=C, same bond lengths, no
optimisation, so both programs see identical geometries.

    gen_butene.py DIR      writes DIR/{planar,twisted}.{inp,qm}
"""
import math, os, sys

def geom(turn):
    # C=C along z, trans: the methyls sit on opposite sides in the xz plane.
    rcc, rch, rcm, rmh = 1.34, 1.09, 1.50, 1.09
    r120, tet = math.radians(120), math.radians(109.47)
    atoms = []
    for sign in (1, -1):
        zc = sign * rcc / 2
        atoms.append(("C", 0.0, 0.0, zc))
        # the methyl is on +x at the +z end and on -x at the other end
        ux, uz = sign * math.sin(r120), -sign * math.cos(r120)
        mx, mz = ux * rcm, zc + uz * rcm
        atoms.append(("H", -ux * rch, 0.0, zc + uz * rch))
        atoms.append(("C", mx, 0.0, mz))
        ax = (-ux, 0.0, -uz)            # from the methyl C back to the C=C carbon
        e1, e2 = (0.0, 1.0, 0.0), (ax[2], 0.0, -ax[0])
        for k in range(3):
            phi = math.radians(180 + 120 * k)
            c, sn = math.cos(tet), math.sin(tet)
            v = [c * ax[i] + sn * (math.cos(phi) * e2[i] + math.sin(phi) * e1[i]) for i in range(3)]
            atoms.append(("H", mx + rmh * v[0], rmh * v[1], mz + rmh * v[2]))
    t = math.radians(turn)
    out = []
    for s, x, y, z in atoms:
        if z < 0:
            x, y = x * math.cos(t) - y * math.sin(t), x * math.sin(t) + y * math.cos(t)
        out.append((s, x, y, z))
    return out


def main():
    d = sys.argv[1]
    os.makedirs(d, exist_ok=True)
    for name, turn in (("planar", 0), ("twisted", 90)):
        g = geom(turn)
        xyz = "".join("%s %.8f %.8f %.8f\n" % a for a in g)
        open(os.path.join(d, name + ".xyz"), "w").write(xyz)
        for tag, kw, rot in (("rks", "RKS", ""), ("uks", "UKS", "  Rotate {15, 16, 45, 1, 1} end\n")):
            open(os.path.join(d, "%s_%s.inp" % (name, tag)), "w").write(
                "! %s B3LYP 6-31G* TightSCF NoAutoStart\n%%scf\n  MaxIter 300\n%send\n* xyz 0 1\n%s*\n" % (kw, rot, xyz))
        open(os.path.join(d, name + ".qm"), "w").write(
            "charge 0\nmultiplicity 1\nmethod ub3lyp\nbasis 6-31G*\nlocalise false\nmaxiter 300\nguess_mix true\ngeometry\n%send\n" % xyz)

main()
