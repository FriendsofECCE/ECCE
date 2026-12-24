#!/usr/bin/env python3
"""ecce-gmxanalysis hbond against `gmx hbond`, bond by bond (#822).

The frames are the stored ones of the SPC/E water example (977 molecules, 201
frames), once in a cubic and once in a triclinic box.  gmx hbond is the
implementation of GROMACS 2024 and later (written against 2025.2), whose index
file lists donor, hydrogen and acceptor per frame.  An atom pair can lie on the
distance or angle limit to the last stored digit, so 0.1 % of the bonds may
differ.  The correlation C(t) is worked out here from gmx's bonds, by its
definition; tolerance 0.002.  SKIPs (77) without such a gmx.
"""
import csv
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
CLI = os.path.join(REPO, "scripts", "ecce_gmxanalysis.py")
WATER = os.path.join(REPO, "data", "client", "examples", "genchem", "gases-liquids-solids",
                     "gromacs-water-spce", "1-dynamics")
SHARE = 1.0e-3
CTOL = 2.0e-3
FIRST = 300      # waters of the first group
MDP = """integrator = md
nsteps = 0
cutoff-scheme = Verlet
coulombtype = Cut-off
rcoulomb = 1.0
rvdw = 1.0
pbc = xyz
"""
BOXES = (("cubic", "3.1 3.1 3.1"), ("triclinic", "3.1 3.0 2.9 0 0 1.0 0 -0.9 1.2"))
failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    failed += not ok


def frames():
    out = []
    for line in open(os.path.join(WATER, "ecce-parse-traj.txt")):
        w = line.split()
        if line.startswith("ECCE-TRAJ frame"):
            out.append([])
        elif len(w) == 4 and w[0] in ("O", "H"):
            out[-1].append([float(v) / 10 for v in w[1:4]])
    return out


def gro(path, mols, box):
    with open(path, "w") as h:
        for k, x in enumerate(mols):
            h.write("water t= %.5f\n%5d\n" % (2.0 * k, len(x)))
            for i, p in enumerate(x):
                m = i // 3
                h.write("%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n" %
                        ((m + 1, "WAT" if m < FIRST else "SOL", ("OW", "HW1", "HW2")[i % 3],
                          (i + 1) % 100000) + tuple(p)))
            h.write(box + "\n")


def gmx_bonds(path):
    """Per frame the set of (donor, hydrogen, acceptor) of a gmx hbond -pf index."""
    out, cur = {}, None
    for line in open(path):
        m = re.match(r"\[\s*(\S.*?)\s*\]", line)
        if m:
            f = re.match(r"hbonds.*_frame_(\d+)$", m.group(1))
            cur = out.setdefault(int(f.group(1)), []) if f else None
        elif cur is not None:
            cur.extend(int(v) for v in line.split())
    return [set(zip(v[0::3], v[1::3], v[2::3])) for _, v in sorted(out.items())]


def main():
    gmx = shutil.which("gmx")
    if not gmx:
        print("SKIP: gmx is not installed")
        return 77
    helptext = subprocess.run([gmx, "hbond", "-h"], stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True).stdout
    if "-hbr" not in helptext or "-pf" not in helptext:
        print("SKIP: this gmx hbond is older than GROMACS 2024")
        return 77
    env = dict(os.environ, ECCE_MDANALYSIS=os.path.abspath(sys.argv[1]), GMX_MAXBACKUP="-1",
               ECCE_GROMACS=gmx)
    env.setdefault("OMP_NUM_THREADS", "2")
    work = tempfile.mkdtemp(prefix="hbond-oracle-")

    def run(args):
        r = subprocess.run([gmx] + args, cwd=work, env=env, text=True, stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if r.returncode:
            print(r.stdout[-1500:])
            raise SystemExit("FAIL gmx %s" % args[0])

    def cli(calc, *args):
        r = subprocess.run([sys.executable, CLI, calc, "hbond"] + list(args), env=env, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        return r.returncode, r.stdout, r.stderr

    try:
        stored = frames()
        n = len(stored[0])
        waters = n // 3
        check(len(stored) >= 20 and waters > FIRST and all(len(f) == n for f in stored),
              "%d stored frames of %d waters" % (len(stored), waters))
        itp = open(os.path.join(WATER, "spce.itp")).read()
        molecule = itp[itp.index("[ moleculetype ]"):]
        with open(os.path.join(work, "topol.top"), "w") as h:
            h.write(itp + "\n" + molecule.replace("SOL", "WAT") +
                    "\n[ system ]\nwater\n[ molecules ]\nWAT %d\nSOL %d\n" % (FIRST, waters - FIRST))
        open(os.path.join(work, "run.mdp"), "w").write(MDP)
        with open(os.path.join(work, "two.ndx"), "w") as h:
            for name, a, b in (("ref_wat", 1, 3 * FIRST), ("ref_sol", 3 * FIRST + 1, n), ("ref_whole", 1, n)):
                h.write("[ %s ]\n" % name)
                for i in range(a, b + 1, 15):
                    h.write(" ".join(str(j) for j in range(i, min(i + 15, b + 1))) + "\n")
        for kind, box in BOXES:
            gro(os.path.join(work, "start.gro"), stored[:1], box)
            gro(os.path.join(work, "frames.gro"), stored, box)
            calc = os.path.join(work, kind)
            out = os.path.join(calc, "Outputs")
            os.makedirs(out)
            tpr, xtc = os.path.join(out, "topol.tpr"), os.path.join(out, "traj.xtc")
            run(["grompp", "-f", "run.mdp", "-c", "start.gro", "-p", "topol.top", "-o", tpr,
                 "-maxwarn", "5"])
            run(["trjconv", "-f", "frames.gro", "-o", xtc])
            for r, t, sel, limit in (
                    ("ref_whole", "ref_whole", ["--ref", "all"], ()),
                    ("ref_wat", "ref_sol", ["--ref", "residue:WAT", "--sel", "residue:SOL"], ()),
                    ("ref_whole", "ref_whole", ["--ref", "all"], ("0.4", "40"))):
                what = "%s, %s%s" % (kind, " and ".join(sel[1::2]),
                                     ", %s nm %s degrees" % limit if limit else "")
                args = ["hbond", "-s", tpr, "-f", xtc, "-n", "two.ndx", "-r", r, "-t", t,
                        "-num", "num.xvg", "-o", "hb.ndx", "-pf"]
                if limit:
                    args += ["-cutoff", limit[0], "-hbr", limit[0], "-hba", limit[1]]
                    sel = sel + ["--distance", limit[0], "--angle", limit[1]]
                run(args)
                ref = gmx_bonds(os.path.join(work, "hb.ndx"))
                number = [int(float(l.split()[1])) for l in open(os.path.join(work, "num.xvg"))
                          if l[0] not in "#@&\n"]
                bonds = sum(len(s) for s in ref)
                rc, text, err = cli(calc, *(sel + ["--pairs", "1000000", "--json"]))
                res = json.loads(text.strip().splitlines()[-1]) if text.strip() else {}
                if rc or "table" not in res or len(ref) != len(stored) or not bonds:
                    check(False, "%s: %d frames with %d bonds from gmx; %s"
                          % (what, len(ref), bonds, err.strip()))
                    continue
                mine = res["series"][0]["values"]
                worst = max(abs(p - q) for p, q in zip(mine, number))
                check(len(mine) == len(number) and worst <= max(1, SHARE * max(number)),
                      "%s: %d to %d bonds per frame, largest difference from gmx %d"
                      % (what, min(mine), max(mine), worst))
                want = {}
                for s in ref:
                    for b in s:
                        want[b] = want.get(b, 0) + 1
                rows = res["table"]["rows"]
                got = dict((tuple(q[6:9]), round(q[3] * len(ref) / 100)) for q in rows)
                off = sum(abs(want.get(b, 0) - got.get(b, 0)) for b in set(want) | set(got))
                check(len(rows) == res["table"]["total"] and off <= SHARE * bonds,
                      "%s: %d pairs, occupancies differ from gmx in %d of %d bonds"
                      % (what, len(rows), off, bonds))
                occ = [q[3] for q in rows]
                far, wide = (float(v) for v in limit or ("0.35", "30"))
                check(occ == sorted(occ, reverse=True) and max(q[4] for q in rows) <= far and
                      max(q[5] for q in rows) <= wide, "%s: sorted, within the limits" % what)
                corr = res["correlation"]["series"][0]["values"]
                exact = [sum(len(ref[i] & ref[i + k]) for i in range(len(ref) - k)) /
                         float(sum(len(s) for s in ref[:len(ref) - k])) for k in range(len(corr))]
                worst = max(abs(p - q) for p, q in zip(corr, exact))
                check(len(corr) == len(ref) // 2 + 1 and worst <= CTOL,
                      "%s: C(t) at %d lags, C after one frame %.4f, largest difference %.1e"
                      % (what, len(corr), corr[1], worst))

        calc = os.path.join(work, "cubic")
        rc, text, _ = cli(calc, "--ref", "element:O", "--csv", "--pairs", "3")
        rows = list(csv.reader(text.splitlines()))
        check(rc == 0 and rows[0][:5] == ["time (ps)", "hydrogen bonds", "lag time (ps)", "C(t)",
                                          "donor"] and len(rows) == len(stored) + 1 and
              rows[3][4] and not rows[4][4],
              "CSV, oxygens alone keep their hydrogens: %s" % rows[:2])
        rc, text, _ = cli(calc, "--ref", "all", "--pairs", "3")
        check(rc == 0 and "highest occupancy of" in text and "intermittent" in text,
              "the text says how many pairs there are and which lifetime it is")
        rc, _, err = cli(calc, "--ref", "element:H")
        check(rc == 2 and "no donor" in err, "a group without donors: %s" % err.strip())
        rc, _, err = cli(calc, "--ref", "all", "--distance", "1.6")
        check(rc == 2 and "half the periodic box" in err, "too long a distance: %s" % err.strip())
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
