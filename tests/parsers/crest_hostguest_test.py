#!/usr/bin/env python3
"""CREST host and guest: crest.conformers turns a frame with a "hostguest:"
line into HGEINT (the conformer against the parts relaxed apart) and HGDEPTH
(how deep the guest's centre lies inside the host's hull), and ai.crest
writes the $hostguest block with the split, charges and methods.

The host is a cube of eight atoms 3 A from the centre; the guest is one atom
at the centre (depth 3 A) or 6 A out along x (depth -3 A)."""
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PARSERS = os.environ.get('ECCE_TEST_PARSERS_DIR') or os.path.join(REPO, "scripts", "parsers")
failures = []


def check(ok, what):
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def frame(guest, energy=-10.0, hostE=-9.0, guestE=-0.99):
    cube = [(x, y, z) for x in (-3, 3) for y in (-3, 3) for z in (-3, 3)]
    lines = ["energy: %.6f relative: 0.0000" % energy,
             "hostguest: host 1-8 %.6f guest 9 %.6f" % (hostE, guestE)]
    lines += ["C %.6f %.6f %.6f" % p for p in cube]
    lines.append("O %.6f %.6f %.6f" % guest)
    out = subprocess.run([sys.executable, os.path.join(PARSERS, "crest.conformers")],
                         input="\n".join(lines) + "\n", stdout=subprocess.PIPE,
                         universal_newlines=True, cwd=PARSERS).stdout
    vals = dict(re.findall(r"key: (\w+)\nsize:\n1\nvalues:\n(\S+)", out))
    return vals


inside = frame((0.0, 0.0, 0.0))
check(abs(float(inside.get("HGEINT", "nan")) - (-0.01 * 627.5094740631)) < 1e-3,
      "HGEINT = (E - Ehost - Eguest) in kcal/mol (%s)" % inside.get("HGEINT"))
check(abs(float(inside.get("HGDEPTH", "nan")) - 3.0) < 0.35,
      "guest at the centre: depth 3 A (%s)" % inside.get("HGDEPTH"))
outside = frame((6.0, 0.0, 0.0))
check(abs(float(outside.get("HGDEPTH", "nan")) + 3.0) < 0.35,
      "guest 6 A out: depth -3 A (%s)" % outside.get("HGDEPTH"))
plain = subprocess.run([sys.executable, os.path.join(PARSERS, "crest.conformers")],
                       input="energy: -1.0 relative: 0.0000\nO 0.0 0.0 0.0\n",
                       stdout=subprocess.PIPE, universal_newlines=True, cwd=PARSERS).stdout
check("HGEINT" not in plain and "CONFREL" in plain, "no hostguest line: no HGEINT, CONFREL as before")

split = os.environ.get("ECCE_DOCKSPLIT") or os.path.join(REPO, "build-cmake", "ecce-docksplit")
if os.access(split, os.X_OK):
    work = tempfile.mkdtemp(prefix="crest-hg-")
    with open(os.path.join(work, "x.param"), "w") as h:
        h.write("title: x\nCharge: 1\nChemSys.Multiplicity: 1\nRunType: Conformer Search\n"
                "Theory: GFN2//GFN-FF\nES.Theory.Solvent.Model: ALPB\n"
                "ES.Theory.Solvent.Name: methanol\nES.Runtype.Conformers.NCI: 1\n"
                "ES.Runtype.HostGuest.Analyse: 1\n")
    with open(os.path.join(work, "x.frag"), "w") as h:
        h.write("x\ntitle: molecule\nnum_atoms: 9\natom_info: symbol cart\natom_list:\n"
                "O -1.551 -0.114 0.0\nH -1.934 0.762 0.0\nH -0.600 0.041 0.0\n"
                "C 2.0 0.0 0.0\nO 3.4 0.0 0.0\nH 3.7 0.9 0.0\nH 1.6 1.0 0.0\n"
                "H 1.6 -0.5 0.9\nH 1.6 -0.5 -0.9\n")
    with open(os.path.join(work, "deck.tpl"), "w") as h:
        h.write("##CrestHeader##\n##chemsys##\n")
    env = dict(os.environ, ECCE_HOME=REPO, ECCE_DOCKSPLIT=split)
    r = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.crest"), "-p", "-f", "-n", "x",
                        "-t", "deck.tpl"], cwd=work, env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE)
    deck = open(os.path.join(work, "deck.tpl")).read()
    check(r.returncode == 0, "ai.crest ran (%d)" % r.returncode)
    check("$hostguest\nhost 4-9\nguest 1-3\nhostcharge 1\nhostuhf 0\nguestcharge 0\n"
          "opt --gfnff\nsp --gfn 2\nsolvent --alpb methanol\n$end\n9\n" in deck,
          "the $hostguest block: smallest molecule as guest, the rest of the charge "
          "on the host, GFN2//GFN-FF as relax + single point")
else:
    print("skip the ai.crest part: no ecce-docksplit at %s" % split)

print("FAIL %d" % len(failures) if failures else "PASS")
sys.exit(1 if failures else 0)
