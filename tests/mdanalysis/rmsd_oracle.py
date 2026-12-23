#!/usr/bin/env python3
"""ecce-gmxanalysis rms (#822) against a plain numpy script, on the stored
NaCl-in-water run of tests/apps/fixtures/umbrella-nacl (51 frames, 2 ps apart),
for the four references: the start, a frame, the average structure and the
starting structure of another calculation.

The frames are read back by `gmx trjconv -pbc whole` as text; the molecule
following across the box and the fit (Kabsch by SVD, not the program's
quaternion) are written here.  SKIPs (77) without gmx.

  rmsd_oracle.py <mdanalysis>
"""
import os
import shutil
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
CLI = os.path.join(REPO, "scripts", "ecce_gmxanalysis.py")
FIX = os.path.join(REPO, "tests", "apps", "fixtures", "umbrella-nacl")
MASS = {"NA": 22.99, "CL": 35.45, "OW": 16.0, "HW1": 1.008, "HW2": 1.008}
failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    failed += not ok


def frames(path):
    lines = open(path).read().split("\n")
    out, i = [], 0
    while i + 1 < len(lines) and lines[i + 1].strip():
        n = int(lines[i + 1])
        xyz = np.array([[float(l[20:28]), float(l[28:36]), float(l[36:44])]
                        for l in lines[i + 2:i + 2 + n]])
        out.append(((float(lines[i].split("t=")[1].split()[0]) if "t=" in lines[i] else 0.0), xyz, float(lines[i + 2 + n].split()[0])))
        i += n + 3
    return out


def read_gro(path):
    f = frames(path)
    return f[0][1]


def follow(fr, mol):
    """Each molecule's centre moved to the periodic image nearest its previous one."""
    out, prev = [], None
    for t, xyz, edge in fr:
        xyz = xyz.copy()
        c = np.array([xyz[m].mean(0) for m in mol])
        if prev is not None:
            step = c - prev
            shift = -edge * np.round(step / edge)
            for k, m in enumerate(mol):
                xyz[m] += shift[k]
            c += shift
        prev = c
        out.append((t, xyz))
    return out


def fit(x, ref, m):
    """x rotated and moved onto ref, mass-weighted (Kabsch)."""
    cx, cr = (m[:, None] * x).sum(0) / m.sum(), (m[:, None] * ref).sum(0) / m.sum()
    u, s, vt = np.linalg.svd(((x - cx) * m[:, None]).T @ (ref - cr))
    d = np.sign(np.linalg.det(u @ vt))
    r = u @ np.diag([1, 1, d]) @ vt
    return (x - cx) @ r + cr


def rmsd(frs, ref, m):
    out = []
    for xyz in frs:
        y = fit(xyz, ref, m)
        out.append(np.sqrt((m * ((y - ref) ** 2).sum(1)).sum() / m.sum()))
    return np.array(out)


def cli(env, args):
    r = subprocess.run([sys.executable, CLI] + args + ["--json"], env=env, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    import json
    return json.loads(r.stdout), r.stderr


def main():
    if len(sys.argv) < 2 or not shutil.which("gmx"):
        return 77
    env = dict(os.environ, ECCE_MDANALYSIS=os.path.abspath(sys.argv[1]), GMX_MAXBACKUP="-1")
    work = tempfile.mkdtemp(dir=os.getcwd())
    try:
        calc, other = os.path.join(work, "a"), os.path.join(work, "b")
        for d in (calc, other):
            os.makedirs(os.path.join(d, "Outputs"))
        shutil.copy(os.path.join(FIX, "pull", "topol.tpr"), os.path.join(calc, "Outputs"))
        shutil.copy(os.path.join(FIX, "pull", "traj.xtc"), os.path.join(calc, "Outputs"))
        shutil.copy(os.path.join(FIX, "w01", "topol.tpr"), os.path.join(other, "Outputs"))
        sh = lambda args, f=0, i="0\n": subprocess.run(
            ["gmx"] + args, cwd=work, input=i.encode(), stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, check=True)
        tpr = os.path.join(calc, "Outputs", "topol.tpr")
        sh(["trjconv", "-f", os.path.join(calc, "Outputs", "traj.xtc"), "-s", tpr, "-pbc", "whole",
            "-o", "fr.gro"], 0)
        sh(["editconf", "-f", os.path.join(other, "Outputs", "topol.tpr"), "-o", "other.gro"], 0)
        sh(["trjconv", "-f", "other.gro", "-s", os.path.join(other, "Outputs", "topol.tpr"),
            "-pbc", "whole", "-o", "otherw.gro"], 0)
        sh(["editconf", "-f", tpr, "-o", "start.gro"], 0)
        sh(["trjconv", "-f", "start.gro", "-s", tpr, "-pbc", "whole", "-o", "startw.gro"], 0)
        gro = open(os.path.join(FIX, "pull", "conf.gro")).read().split("\n")[2:3160]
        names = [l[10:15].strip() for l in gro]
        mol = []
        for i, l in enumerate(gro):
            if mol and int(l[0:5]) == int(gro[mol[-1][0]][0:5]):
                mol[-1].append(i)
            else:
                mol.append([i])
        use = [i for i, n in enumerate(names) if n in ("OW", "HW1", "HW2")]
        m = np.array([MASS[names[i]] for i in use])
        fr = follow(frames(os.path.join(work, "fr.gro")), [[0], [1]] + mol[2:])
        start_x = read_gro(os.path.join(work, "startw.gro"))[use]
        t = np.array([f[0] for f in fr])
        xs = [f[1][use] for f in fr]
        other_x = read_gro(os.path.join(work, "otherw.gro"))[use]
        base = ["--group", "residue:SOL", "--keep"]
        cases = [
            ("start", ["--against", "start"], start_x),
            ("frame 20 ps", ["--against", "frame", "--refframe", "20"], xs[10]),
        ]
        # The average of the frames fitted on the start, then fitted on itself.
        mean = np.mean([fit(x, start_x, m) for x in xs], axis=0)
        cases.append(("average", ["--against", "average"], mean))
        cases.append(("other calculation", ["--against", "calc", "--refcalc", other], other_x))
        for label, args, ref in cases:
            res, err = cli(env, [calc, "rms"] + base + args)
            if "error" in res:
                check(False, "%s: %s" % (label, res["error"]))
                continue
            got = np.array(res["series"][0]["values"])
            want = rmsd(xs, ref, m)
            check(len(got) == len(want) and np.abs(got - want).max() < 1e-4,
                  "%s: %d frames, largest difference %.2g nm (RMSD %.4g to %.4g)" % (
                      label, len(got), np.abs(got - want).max(), want.min(), want.max()))
            check(label.split()[0] in res["series"][0]["name"] or label == "start"
                  or label == "other calculation", "%s: named in the plot: %s" % (
                      label, res["series"][0]["name"]))
        res, _ = cli(env, [calc, "rms", "--group", "residue:SOL", "--begin", "20", "--end", "60"])
        got = np.array(res["series"][0]["values"])
        want = rmsd(xs, start_x, m)[(t >= 20) & (t <= 60)]
        check(len(got) == len(want) and np.abs(got - want).max() < 1e-4,
              "window 20 to 60 ps: %d frames" % len(got))
    finally:
        shutil.rmtree(work)
    return 1 if failed else 0


sys.exit(main())
