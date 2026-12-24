#!/usr/bin/env python3
"""qm_rigid_scan: a scan on an Energy run steps the coordinate and relaxes
nothing (#818).

    rigid_scan_test.py ECCE_QM_EXE

Checks: every point has the coordinate asked for; every other bond length
of the molecule is the input's; the energy of a point is that of a plain
Energy run on that point's structure; the table is the relaxed scan's.
"""
import math, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from scan_cases import CASES
from scan_test import blocks, coordinate

fails = 0


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def deck(case, runtype, points):
    kind, a, b, n = case["scan"]
    s = "runtype %s\nmethod %s\nbasis %s\nmultiplicity %d\nconv_energy 1e-10\n" % (
        runtype, case["method"], case["basis"], case["mult"])
    s += "geometry\n" + "".join("%s %.8f %.8f %.8f\n" % at for at in case["atoms"]()) + "end\n"
    if runtype == "energy" and points:
        s += "scan\n%s %g %g %d\nend\n" % (kind, a, b, points)
    return s


def run(exe, text):
    with tempfile.TemporaryDirectory() as work:
        f = os.path.join(work, "in.qm")
        open(f, "w").write(text)
        p = subprocess.run([exe, f], capture_output=True, text=True, cwd=work)
    if p.returncode:
        raise RuntimeError(p.stdout[-300:] + p.stderr[-300:])
    return p.stdout


def frame(block):
    rows = [l.split() for l in block.splitlines() if l.strip()]
    return [(r[1], tuple(float(v) for v in r[2:5])) for r in rows]


def bonds(xyz):
    return {(i, j): math.dist(xyz[i], xyz[j]) for i in range(len(xyz)) for j in range(i + 1, len(xyz))
            if math.dist(xyz[i], xyz[j]) < 1.7}


def main():
    exe = sys.argv[1]
    case = CASES["ethane_hf_sto3g"]
    out = run(exe, deck(case, "energy", 4))
    rows = [l.split() for l in blocks(out, "scan_table")[-1].splitlines()]
    check(len(rows) == 4 and all(r[3] == "yes" for r in rows), "four points, all converged")
    frames = [frame(b) for b in re.findall(r"^begin scan_geometry\b[^\n]*\n(.*?)^end scan_geometry", out, re.S | re.M)]
    start = [(x, y, z) for _, x, y, z in case["atoms"]()]
    ref = bonds(start)
    want = [60.0, 100.0, 140.0, 180.0]
    xyz = [[p for _, p in f] for f in frames]
    check(len(frames) == 4, "a structure for every point")
    check(all(abs(((coordinate("torsion", (3, 1, 2, 6), x) - w + 180) % 360) - 180) < 1e-4
              for x, w in zip(xyz, want)), "the torsion of every point")
    worst = max(abs(b[k] - ref[k]) for b in map(bonds, xyz) for k in ref)
    check(worst < 1e-5, "bond lengths stay the input's (largest change %.2e A)" % worst)
    check(all(abs(float(r[1]) - w) < 1e-4 for r, w in zip(rows, want)), "table coordinate in degrees")
    one = "runtype energy\nmethod hf\nbasis STO-3G\nmultiplicity 1\nconv_energy 1e-10\ngeometry\n" + \
          "".join("%s %.8f %.8f %.8f\n" % ((s,) + p) for s, p in frames[2]) + "end\n"
    m = re.search(r"^energy_total\s+(-\d+\.\d+)", run(exe, one), re.M)
    e = float(m[1]) if m else None
    check(e is not None and abs(e - float(rows[2][2])) < 1e-7, "a point's energy is a plain energy at its structure")
    h2 = CASES["h2_rhf_631gs"]
    out = run(exe, deck(h2, "energy", 6))
    rows = [l.split() for l in blocks(out, "scan_table")[-1].splitlines()]
    check([round(float(r[1]), 4) for r in rows] == [0.5, 1.0, 1.5, 2.0, 2.5, 3.0], "H2 bond points")
    # The points say whether their SCF converged, and so does the exit code.
    with tempfile.TemporaryDirectory() as work:
        f = os.path.join(work, "in.qm")
        open(f, "w").write(deck(h2, "energy", 3) + "maxiter 1\n")
        p = subprocess.run([exe, f], capture_output=True, text=True, cwd=work)
    rows = [l.split() for l in blocks(p.stdout, "scan_table")[-1].splitlines()]
    check(len(rows) == 3 and all(r[3] == "no" for r in rows), "points without a converged SCF are marked")
    check(p.returncode == 1, "and the run ends with an error (exit code %d)" % p.returncode)
    print("FAILED" if fails else "ok")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
