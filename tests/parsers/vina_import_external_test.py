#!/usr/bin/env python3
"""A Vina run made at the command line has no ECCE-DOCK-FRAME blocks; vina.expt
must build the system from the run directory (receptor pdbqt + the --out poses
file) and give the poses and scores the ECCE route gives.  Anything it cannot
establish -- a covalent ligand, no receptor, no score, two candidate poses
files -- must be refused with a message and write nothing (#1342).
"""
import math
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from eccejobmonitor_sim import read_desc, replay, run_parser, parse_parser_output  # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))
EXPT = os.path.join(REPO, "scripts", "parsers", "vina.expt")
PARSERS = os.path.join(REPO, "scripts", "parsers")

failures = []


def check(ok, msg):
    print(("ok   " if ok else "FAIL ") + msg)
    if not ok:
        failures.append(msg)


def atom(i, name, x, y, z, t):
    return "ATOM  %5d %-4s UNL A   1    %8.3f%8.3f%8.3f  1.00  0.00    +0.000 %-2s\n" % (i, name, x, y, z, t)


RECEPTOR = [(1.25 * i, 1.3 * 0.4 * (i % 2), 0.0) for i in range(30)]
OUTPUT = """AutoDock Vina v1.2.5
Scoring function : vina
Exhaustiveness: 8
mode |   affinity | dist from best mode
     | (kcal/mol) | rmsd l.b.| rmsd u.b.
-----+------------+----------+----------
   1         -5.2          0          0
   2         -4.1      1.000      2.000
"""


def ring(cx, cy, dx=0.0):
    pts = [(cx + dx + 1.4 * math.cos(k * math.pi / 3), cy + 1.4 * math.sin(k * math.pi / 3), 0.0)
           for k in range(6)]
    return pts


def poses(rings, scores):
    out = ""
    for n, (r, sc) in enumerate(zip(rings, scores), 1):
        out += "MODEL %d\n" % n
        if sc is not None:
            out += "REMARK VINA RESULT:   %6.3f      0.000      0.000\n" % sc
        out += "ROOT\n"
        for i, (x, y, z) in enumerate(r, 1):
            out += atom(i, "C%d" % i, x, y, z, "A")
        out += "ENDROOT\nTORSDOF 0\nENDMDL\n"
    return out


COVALENT = [(12.5, 1.5, 0.0), (13.9, 1.5, 0.0), (14.6, 2.7, 0.0),
            (13.9, 3.9, 0.0), (12.5, 3.9, 0.0), (11.8, 2.7, 0.0)]


def make_run(d, covalent=False, receptor=True, scores=(-5.2, -4.1), extra=None, clash_pose=None):
    open(os.path.join(d, "run.out"), "w").write(OUTPUT)
    if receptor:
        with open(os.path.join(d, "protein_prep.pdbqt"), "w") as f:
            for i, (x, y, z) in enumerate(RECEPTOR, 1):
                f.write(atom(i, "C", x, y, z, "C"))
    r1 = ring(10, 4.0)
    if covalent:  # the ligand's first atom 1.5 A from receptor atom 11
        r1 = COVALENT
    rings = [r1, ring(10, 5.0)]
    if clash_pose:
        rings[clash_pose - 1] = COVALENT
    open(os.path.join(d, "lig_vinaout_7.pdbqt"), "w").write(poses(rings, list(scores)))
    if extra:
        extra(d)


def run_expt(d):
    return subprocess.run([sys.executable, EXPT, "run.out"], cwd=d, capture_output=True, text=True)


def case(name, expect_ok, needle=None, **kw):
    work = tempfile.mkdtemp(prefix="vinaext-")
    try:
        extra = kw.pop("extra", None)
        make_run(work, extra=extra, **kw)
        r = run_expt(work)
        msg = (r.stdout + r.stderr).strip()
        if expect_ok:
            check(r.returncode == 0, "%s: imported (%s)" % (name, msg))
            if r.returncode:
                return
            frag = open(os.path.join(work, "run.frag")).read()
            check("num_atoms:\t36" in frag, "%s: system is receptor 30 + ligand 6 atoms" % name)
            desc = read_desc(os.path.join(PARSERS, "vina.desc"))
            res = replay(desc, os.path.join(work, "run.out"))
            scores = []
            for e in desc.live_entries():
                for blk in res.delivered_for(e):
                    so, _, rc = run_parser(PARSERS, e, blk,
                                           parse_args=('.', 'Docking (Vina)', 'SE', 'Vina', '0'))
                    for rec in parse_parser_output(so):
                        if rec["key"] == "POSESCORE":
                            scores.append(float(" ".join(rec["sections"]["values"])))
            check(scores == [-5.2, -4.1], "%s: POSESCORE per pose %s" % (name, scores))
        else:
            check(r.returncode == 1, "%s: refused (exit %d)" % (name, r.returncode))
            check(needle in msg, "%s: message names the reason (%r in %r)" % (name, needle, msg))
            check(not os.path.exists(os.path.join(work, "run.frag")), "%s: nothing written" % name)
    finally:
        shutil.rmtree(work, True)


case("external run", True)
case("covalent ligand", False, "cannot tell receptor from ligand", covalent=True)
case("no receptor", False, "no receptor pdbqt", receptor=False)
case("pose without score", False, "no REMARK VINA RESULT", scores=(-5.2, None))
case("two poses files", False, "2 poses files",
     extra=lambda d: shutil.copy(os.path.join(d, "lig_vinaout_7.pdbqt"), os.path.join(d, "other.pdbqt")))
case("flexible receptor", False, "BEGIN_RES",
     extra=lambda d: open(os.path.join(d, "lig_vinaout_7.pdbqt"), "a").write("BEGIN_RES\n"))

case("clash in pose 2", False, "pose 2", clash_pose=2)


def conf_absent_out(d):
    open(os.path.join(d, "dock.conf"), "w").write(
        "receptor = protein_prep.pdbqt\nout = run_today.pdbqt\n")


case("conf names absent out", False, "run_today.pdbqt", extra=conf_absent_out)
case("conf names absent out: names the conf", False, "dock.conf", extra=conf_absent_out)


def conf_absent_rec(d):
    open(os.path.join(d, "dock.conf"), "w").write(
        "receptor = gone.pdbqt\nout = lig_vinaout_7.pdbqt\n")


case("conf names absent receptor", False, "gone.pdbqt", extra=conf_absent_rec)

print("%d failure(s)" % len(failures))
sys.exit(1 if failures else 0)
