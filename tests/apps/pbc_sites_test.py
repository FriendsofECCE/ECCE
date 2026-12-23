#!/usr/bin/env python3
"""The Periodic Builder's Sites fold (#699) in a real Builder, headless.

    tests/apps/pbc_sites_test.py            own Xvfb and services

Reuses pbc_edit_test's harness.  A caesium chloride CIF replicated 2 x 2 x 2
is changed by label and distance; the geometry is checked in tests/siteops.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import pbc_edit_test as pe                                    # noqa: E402

CIF = """data_cscl
_cell_length_a 4.12
_cell_length_b 4.12
_cell_length_c 4.12
_cell_angle_alpha 90
_cell_angle_beta 90
_cell_angle_gamma 90
_symmetry_space_group_name_H-M 'P 1'
loop_
_atom_site_label
_atom_site_type_symbol
_atom_site_fract_x
_atom_site_fract_y
_atom_site_fract_z
Cs1 Cs 0.5 0.5 0.5
Cl1 Cl 0.1 0.1 0.1
"""

LOAD = ["cmd clear", "importfile @CIF@", "pbcopen", "pbcpress replicate 2"]

CASES = (
    ("replace", LOAD + ["pbcsites replace sites=Cs1 new=Na n=2"],
     {"Cs": 6, "Na": 2, "Cl": 8}, ""),
    #  The label of a replaced atom follows it: Cs1 names what is left.
    ("replace-twice", LOAD + ["pbcsites replace sites=Cs1 new=Na n=2",
                              "pbcsites replace sites=Cs1 new=K n=all"],
     {"K": 6, "Na": 2, "Cl": 8}, ""),
    ("undo", LOAD + ["pbcsites replace sites=Cs1 new=Na n=25%",
                     "fragdump built", "undo"], {"Cs": 8, "Cl": 8}, ""),
    ("remove", LOAD + ["pbcsites remove sites=Cl1 n=50%"],
     {"Cs": 8, "Cl": 4}, ""),
    ("add", LOAD + ["pbcsites add sites=Cl new=H n=1"],
     {"Cs": 8, "Cl": 8, "H": 1}, ""),
    ("fill", LOAD + ["pbcsites remove sites=Cs1 n=1",
                     "pbcsites fill new=Li n=1 radius=0.5"],
     {"Cs": 7, "Cl": 8, "Li": 1}, ""),
)


def problems(work, case):
    name, _script, expected, _heavy = case
    found = []

    def counts(dump):
        have = {}
        for atom in dump["atoms"]:
            have[atom[0]] = have.get(atom[0], 0) + 1
        return have

    final = pe.readDump(os.path.join(work, "final.txt"))
    if counts(final) != expected:
        found.append("final: %s, expected %s" % (counts(final), expected))
    if final["counts"].get("lattice") != 1:
        return found + ["final: no lattice"]
    vec = final["vectors"]
    if name != "undo" and abs(vec[0][0] - 8.24) > 1e-6:
        found.append("final: a is %.4f, expected 2 x 4.12" % vec[0][0])
    if name == "replace":
        na = [a[1] for a in final["atoms"] if a[0] == "Na"]
        far = 4.12 * 3 ** 0.5
        if len(na) == 2 and abs(pe.imageDistance(na[0], na[1], vec) - far) > 1e-3:
            found.append("the two Na are not on a body diagonal")
    if name == "undo":
        built = counts(pe.readDump(os.path.join(work, "built.txt")))
        if built != {"Cs": 6, "Na": 2, "Cl": 8}:
            found.append("built: %s before undo" % built)
    return found


def main():
    run = pe.check

    def check(*args, **kwargs):
        #  Written only now, inside the isolated state directory.
        cif = os.path.join(pe.fixture.stateHome(), "pbc-sites-cscl.cif")
        with open(cif, "w") as handle:
            handle.write(CIF)
        pe.CASES = tuple((n, [l.replace("@CIF@", cif) for l in sc], e, h)
                         for n, sc, e, h in CASES)
        return run(*args, **kwargs)

    pe.check = check
    pe.problems = problems
    pe.FIXTURE = "pbc-sites-water"
    return pe.main()


if __name__ == "__main__":
    sys.exit(main())
