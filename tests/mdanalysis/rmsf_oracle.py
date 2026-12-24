#!/usr/bin/env python3
"""ecce-gmxanalysis rmsf against `gmx rmsf`, atom by atom and per residue (#822).

The trajectory is one decane molecule from the stored frames of the General
Chemistry example, placed across the corner of a periodic box and wrapped atom
by atom, so a result without whole molecules would be wrong by nanometres.
One molecule only: gmx rmsf does not follow molecules across the box edge.
gmx rmsf also fits on the reference as it stands, cut or not, so it alone
gets a run input file with the molecule whole.
gmx prints 4 decimals; the tolerance is 1e-4 nm.  SKIPs (77) without gmx.
"""
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
CLI = os.path.join(REPO, "scripts", "ecce_gmxanalysis.py")
DEC = os.path.join(REPO, "data", "client", "examples", "genchem", "gases-liquids-solids",
                   "gromacs-decane-opls", "1-dynamics")
TOL = 1.0e-4
BOX = 4.0
N = 32
MDP = """integrator = md
nsteps = 0
cutoff-scheme = Verlet
coulombtype = Cut-off
rcoulomb = 1.0
rvdw = 1.0
pbc = xyz
"""
failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    failed += not ok


def residue(i):
    """Three residues of mixed mass (atoms 1-5, 6-20, 21-32): number and name."""
    return (1, "HEA") if i <= 5 else (2, "MID") if i <= 20 else (3, "END")


def frames():
    """Molecule 1 (nm) of the stored frames in which the box edge does not cut it."""
    out, mol = [], None
    for line in open(os.path.join(DEC, "ecce-parse-traj.txt")):
        if line.startswith("ECCE-TRAJ frame"):
            mol = []
        elif line.startswith("ECCE-TRAJ"):
            continue
        elif mol is not None and len(mol) < N:
            mol.append([float(v) / 10 for v in line.split()[1:4]])
            if len(mol) == N and max(math.dist(mol[0], p) for p in mol) < 1.5:
                out.append(mol)
    return out


def placed(mol, k):
    """The molecule's centre near the box corner, drifting; the molecule whole.
    Rounded as in a .gro, so that the wrapped copy is the same structure."""
    c = [sum(p[d] for p in mol) / N for d in range(3)]
    return [[round(p[d] - c[d] + 0.03 * k, 3) for d in range(3)] for p in mol]


def wrapped(mol, k):
    return [[v % BOX for v in p] for p in placed(mol, k)]


def gro(path, mols, names):
    with open(path, "w") as h:
        for k, m in enumerate(mols):
            h.write("decane t= %.5f\n%5d\n" % (k, N))
            for i, p in enumerate(m):
                nr, res = residue(i + 1)
                h.write("%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n" % ((nr, res, names[i], i + 1) + tuple(p)))
            h.write("%10.5f%10.5f%10.5f\n" % (BOX, BOX, BOX))


def main():
    gmx = shutil.which("gmx")
    if not gmx:
        print("SKIP: gmx is not installed")
        return 77
    env = dict(os.environ, ECCE_MDANALYSIS=os.path.abspath(sys.argv[1]), GMX_MAXBACKUP="-1",
               ECCE_GROMACS=gmx)
    work = tempfile.mkdtemp(prefix="rmsf-oracle-")

    def run(args, stdin=""):
        r = subprocess.run([gmx] + args, cwd=work, env=env, input=stdin, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if r.returncode:
            print(r.stdout[-1500:])
            raise SystemExit("FAIL gmx %s" % args[0])

    try:
        names, itp, section = [], [], ""
        for line in open(os.path.join(DEC, "decane.itp")):
            if line.startswith("["):
                section = line.split()[1]
            f = line.split()
            if section == "atoms" and len(f) >= 8 and f[0].isdigit():
                f[2], f[3] = (str(v) for v in residue(int(f[0])))
                names.append(f[4])
                line = " ".join(f) + "\n"
            itp.append(line)
        open(os.path.join(work, "decane.itp"), "w").writelines(itp)
        with open(os.path.join(work, "topol.top"), "w") as h:
            h.write('#include "oplsaa.ff/forcefield.itp"\n#include "decane.itp"\n'
                    "[ system ]\ndecane\n[ molecules ]\nDEC 1\n")
        open(os.path.join(work, "run.mdp"), "w").write(MDP)
        whole = frames()
        mols = [wrapped(m, k) for k, m in enumerate(whole)]
        split = sum(max(math.dist(m[0], p) for p in m) > 0.5 * BOX for m in mols)
        check(len(mols) >= 6 and split >= 6,
              "%d stored frames, %d cut by the box edge" % (len(mols), split))
        # The last frame is the starting structure: the reference is cut as well.
        gro(os.path.join(work, "start.gro"), mols[-1:], names)
        gro(os.path.join(work, "whole.gro"), [placed(whole[-1], len(whole) - 1)], names)
        gro(os.path.join(work, "frames.gro"), mols, names)
        out = os.path.join(work, "calc", "Outputs")
        os.makedirs(out)
        tpr, xtc = os.path.join(out, "topol.tpr"), os.path.join(out, "traj.xtc")
        for start, to in (("start.gro", tpr), ("whole.gro", "whole.tpr")):
            run(["grompp", "-f", "run.mdp", "-c", start, "-p", "topol.top", "-o", to,
                 "-maxwarn", "5"])
        run(["trjconv", "-f", "frames.gro", "-o", xtc])

        carbons = [i for i in range(1, N + 1) if names[i - 1].startswith("C")]
        middle = [i for i in range(1, N + 1) if residue(i)[1] == "MID"]
        for sel, idx in (("all", list(range(1, N + 1))), ("element:C", carbons),
                         ("residue:MID", middle)):
            with open(os.path.join(work, "one.ndx"), "w") as h:
                h.write("[ one ]\n%s\n" % " ".join(str(i) for i in idx))
            for per in ("atom", "residue"):
                for window in ([], ["2", "5"]):
                    a = ["rmsf", "-s", "whole.tpr", "-f", xtc, "-n", "one.ndx", "-o", "rmsf.xvg"]
                    c = [sys.executable, CLI, os.path.join(work, "calc"), "rmsf", "--group", sel,
                         "--per", per, "--json"]
                    if per == "residue":
                        a.append("-res")
                    if window:
                        a += ["-b", window[0], "-e", window[1]]
                        c += ["--begin", window[0], "--end", window[1]]
                    run(a, "one\n")
                    ref = [[float(v) for v in l.split()] for l in
                           open(os.path.join(work, "rmsf.xvg")) if l[0] not in "#@&\n"]
                    r = subprocess.run(c, env=env, stdout=subprocess.PIPE, text=True)
                    res = json.loads(r.stdout.strip().splitlines()[-1])
                    what = "%s per %s%s" % (sel, per, " %s-%s ps" % tuple(window) if window else "")
                    if "series" not in res:
                        check(False, "%s: %s" % (what, res.get("error")))
                        continue
                    v = res["series"][0]["values"]
                    same = [int(q[0]) for q in ref] == res["x"]["values"] and len(v) == len(ref)
                    worst = max([abs(p - q[1]) for p, q in zip(v, ref)] or [9])
                    check(same and worst <= TOL and max(v) < 1.0,
                          "%s: %d values up to %.4f nm, largest difference from gmx rmsf %.1e nm"
                          % (what, len(v), max(v), worst))
        r = subprocess.run([sys.executable, CLI, os.path.join(work, "calc"), "rmsf", "--group",
                            "residue:END", "--fit", "element:C", "--csv"], env=env,
                           stdout=subprocess.PIPE, text=True)
        rows = r.stdout.splitlines()
        check(rows[:1] == ["atom number,atom,RMSF (nm)"] and len(rows) == 13 and
              rows[1].startswith("21,END 3 "), "CSV, fitted on another group: %s" % rows[:2])
        r = subprocess.run([sys.executable, CLI, os.path.join(work, "calc"), "rmsf", "--group",
                            "atom:C1"], env=env, stderr=subprocess.PIPE, text=True)
        check(r.returncode == 2 and "at least three atoms" in r.stderr,
              "a fit on one atom is refused: %s" % r.stderr.strip())
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
