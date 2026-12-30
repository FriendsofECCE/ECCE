#!/usr/bin/env python3
"""An unrestricted calculation's beta levels sit at the beta energies (#1563).

    tests/apps/modiagram_unrestricted_test.py

The UKS O2 triplet (tests/modiagram/fixtures/orca-o2-triplet) has its beta
pi* at -0.15662 Eh and its alpha pi* at -0.24384 Eh.  Drawn at the alpha
energy with beta arrows folded in, it looks like the restricted open-shell
run, which is what the General Chemistry O2 pair is there to tell apart.
The MO-diagram dump must carry each calculated level's beta energy,
and no beta bar may be drawn over a level label.
Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "modiagram"))

import apps          # noqa: E402
import capture       # noqa: E402

#  Hartree, from the fixture's ORBENG / ORBENGBETA.
EXPECTED = {"PIG": (-0.24384, -0.15662), "PIU": (-0.49387, -0.42275)}


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    work = tempfile.mkdtemp(prefix="modiagram-unrestricted-")
    dump = os.path.join(work, "o2.dump")
    error = capture.captureOne("orca-o2-triplet",
                               capture.FIXTURES["orca-o2-triplet"], dump, 120)
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)

    check(error is None, "the dump was written (%s)" % error)
    lines = open(dump).read().splitlines() if os.path.exists(dump) else []
    centre = []
    inCentre = False
    for line in lines:
        if line.startswith("column "):
            inCentre = line.strip() == "column centre"
        elif inCentre and line.strip().startswith("level "):
            centre.append(line)
    for irrep, (alpha, beta) in sorted(EXPECTED.items()):
        row = next((l for l in centre if " irrep=%s " % irrep in l), "")
        a = re.search(r" calcEnergy=(-?[0-9.]+)", row)
        b = re.search(r" calcEnergyBeta=(-?[0-9.]+)", row)
        check(a is not None and abs(float(a.group(1)) - alpha) < 1e-4,
              "%s alpha level at %.5f Eh (%s)" % (irrep, alpha, a and a.group(1)))
        check(b is not None and abs(float(b.group(1)) - beta) < 1e-4,
              "%s beta level at its own energy %.5f Eh (%s)"
              % (irrep, beta, b and b.group(1)))
    #  No beta bar over any label of the calculation column.
    capture.KEEP_SCENE_OUT = work
    error = capture.captureOne("orca-o2-triplet-boxes",
                               capture.FIXTURES["orca-o2-triplet-boxes"],
                               os.path.join(work, "boxes.dump"), 120)
    check(error is None, "the boxes were written (%s)" % error)
    path = os.path.join(work, "boxes.txt")
    betas, labels = [], []
    for line in (open(path).read().splitlines() if os.path.exists(path) else []):
        f = line.split()
        if len(f) == 5 and f[0] in ("beta", "label"):
            (betas if f[0] == "beta" else labels).append(tuple(int(v) for v in f[1:]))
    check(len(betas) >= 2 and len(labels) >= 2,
          "beta bars and labels found (%d, %d)" % (len(betas), len(labels)))
    for b in betas:
        for t in labels:
            hit = (b[0] < t[0] + t[2] and t[0] < b[0] + b[2] and
                   b[1] < t[1] + t[3] and t[1] < b[1] + b[3])
            check(not hit, "beta bar %s clear of label %s" % (b, t))
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
