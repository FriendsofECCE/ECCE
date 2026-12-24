#!/usr/bin/env python3
"""Umbrella sampling without gmx on this computer (#1146): find the windows of a
stored pull, write their start structures, and the PMF from the stored windows.

Runs on tests/apps/fixtures/umbrella-nacl with a PATH that has no gmx.  Where gmx
is installed the start structures are also compared with gmx trjconv -dump.

  no_gmx_chain_test.py <mdanalysis>
"""
import glob
import json
import os
import shutil
import subprocess
import sys
import tempfile

try:
    import numpy  # noqa: F401  (WHAM needs it)
except ImportError:
    print("SKIP: numpy is not installed")
    sys.exit(77)

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FIX = os.path.join(ROOT, "tests", "apps", "fixtures", "umbrella-nacl")
CLI = os.path.join(ROOT, "scripts", "ecce_umbrella.py")
# What grompp -pp leaves of the run's topology that ECCE reads: names, masses, bonds.
TOP = """[ defaults ]
1 2 yes 0.5 0.8333
[ atomtypes ]
OW 8 16.00 0.0 A 0.315 0.6364
HW 1 1.008 0.0 A 0.0 0.0
Na 11 22.99 0.0 A 0.333 0.0116
Cl 17 35.45 0.0 A 0.440 0.4184
[ moleculetype ]
SOL 2
[ atoms ]
1 OW 1 SOL OW 1 -0.834 16.0
2 HW 1 SOL HW1 1 0.417 1.008
3 HW 1 SOL HW2 1 0.417 1.008
[ settles ]
1 1 0.09572 0.15139
[ moleculetype ]
NA 1
[ atoms ]
1 Na 1 NA NA 1 1.0
[ moleculetype ]
CL 1
[ atoms ]
1 Cl 1 CL CL 1 -1.0
[ system ]
NaCl in water
[ molecules ]
NA 1
CL 1
SOL 1052
"""
failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    failed += not ok


def main(program):
    work = tempfile.mkdtemp(prefix="nogmx-")
    try:
        calc, out, nothing = (os.path.join(work, n) for n in ("pull", "starts", "nothing"))
        os.mkdir(nothing)
        os.mkdir(calc)
        for n in ("pullx.xvg", "pullf.xvg", "traj.xtc"):      # no topol.tpr: only gmx reads it
            shutil.copy(os.path.join(FIX, "pull", n), calc)
        with open(os.path.join(calc, "ecce_pp.top"), "w") as h:
            h.write(TOP)
        env = dict(os.environ, PATH=nothing, ECCE_MDANALYSIS=os.path.abspath(program))
        env.pop("ECCE_GROMACS", None)

        def run(*args):
            r = subprocess.run([sys.executable, CLI, "--json"] + list(args), env=env,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            res = json.loads(r.stdout or b"{}")
            check(r.returncode == 0 and "error" not in res, "%s runs without gmx %s" % (
                args[0], res.get("error", r.stderr.decode("utf-8", "replace")[-300:])))
            return res

        found = run("windows", calc, "--spacing", "0.05").get("windows", [])
        check(len(found) > 3, "%d windows found" % len(found))
        made = run("extract", calc, "--out", out, "--spacing", "0.05").get("windows", [])
        check([w["frame"] for w in made] == [w["frame"] for w in found] and
              all(os.path.isfile(w["file"]) for w in made), "a start structure for every window")
        for w in made:
            lines = open(w["file"]).read().splitlines()
            na, cl = ([float(l[20 + 8 * k:28 + 8 * k]) for k in range(3)] for l in lines[2:4])
            box = [float(v) for v in lines[-1].split()]
            d = sum(((p - q) - b * round((p - q) / b)) ** 2 for p, q, b in zip(na, cl, box)) ** 0.5
            check(int(lines[1]) == 3158 and abs(d - w["distance"]) < 0.003,
                  "%s: 3158 atoms, the ions %.3f nm apart" % (os.path.basename(w["file"]), d))
        gmx = shutil.which("gmx")
        for w in made if gmx else []:
            ref = os.path.join(work, "ref.gro")
            p = subprocess.run([gmx, "-nobackup", "trjconv", "-s", os.path.join(FIX, "pull", "topol.tpr"),
                                "-f", os.path.join(calc, "traj.xtc"), "-dump", "%.6f" % w["time"], "-o", ref],
                               input=b"0\n", stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            same = p.returncode == 0 and open(ref).read().splitlines()[1:] == open(w["file"]).read().splitlines()[1:]
            check(same, "%s is what gmx trjconv -dump writes" % os.path.basename(w["file"]))
        if not gmx:
            print("     gmx is not installed: not compared with it")

        wins = []
        for d in sorted(glob.glob(os.path.join(FIX, "w0?"))):
            wins.append(os.path.join(work, os.path.basename(d)))
            os.mkdir(wins[-1])
            for n in ("pullx.xvg", "pullf.xvg", "gromacs.mdp"):
                if os.path.exists(os.path.join(d, n)):
                    shutil.copy(os.path.join(d, n), wins[-1])
        pmf = run("wham", *wins).get("pmf", {})
        values = [v for v in (pmf.get("values") or pmf.get("pmf") or []) if v is not None] if isinstance(pmf, dict) else pmf
        check(len(values) > 20, "a PMF of %d points from %d windows" % (len(values), len(wins)))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
