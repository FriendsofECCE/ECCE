#!/usr/bin/env python3
"""mdanalysis --conductivity (#484) against a plain numpy script.

Two runs: the stored NaCl-in-water run of tests/apps/fixtures/umbrella-nacl
(one Na+ and one Cl-, read back by `gmx trjconv` as text), and a synthetic .gro
with 20 + 20 ions whose steps are partly shared by a pair (so the cross terms
are not zero).  The oracle unwraps by rounding the steps, takes the mean-square
displacements over all origins and fits the last 3/4 of the lags, written from
the formulas, not from the program's code.  SKIPs (77) without gmx.

  conductivity_oracle.py <mdanalysis>
"""
import os
import shutil
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PULL = os.path.join(os.path.dirname(HERE), "apps", "fixtures", "umbrella-nacl", "pull")
E, KB, T = 1.602176634e-19, 1.380649e-23, 300.0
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
        box = np.array([float(v) for v in lines[i + 2 + n].split()[:3]])
        out.append((xyz, box, float(lines[i].split("t=")[1].split()[0]) if "t=" in lines[i] else 0.0))
        i += n + 3
    return out


def fit(t, y):
    m = (t >= 0.25 * t[-1])
    return np.polyfit(t[m], y[m], 1)[0] / 6


def singles(cat, ani, qc=1.0, qa=-1.0):
    return [(0, qc, [i], [1.0]) for i in cat] + [(1, qa, [i], [1.0]) for i in ani]


def conductivities(path, ions, dt, f0, f1, vol=None):
    """ions: (kind, charge, atoms, masses); the path of an ion is the centre of mass of
    its atoms, each unwrapped alone and the atoms of an ion started together."""
    fr = frames(path)[f0:f1]
    box = np.array([b for _, b, _ in fr])
    flat = [a for _, _, atoms, _ in ions for a in atoms]
    x = np.array([xyz[flat] for xyz, _, _ in fr])           # frames, atoms, 3
    at = 0
    for _, _, atoms, _ in ions:
        for j in range(1, len(atoms)):
            d = x[0, at + j] - x[0, at]
            x[0, at + j] = x[0, at] + d - box[0] * np.round(d / box[0])
        at += len(atoms)
    step = np.diff(x, axis=0)
    step -= box[1:, None, :] * np.round(step / box[1:, None, :])
    ua = np.concatenate([x[:1], x[0] + np.cumsum(step, axis=0)])
    u = np.zeros((len(ua), len(ions), 3))
    at = 0
    for i, (_, _, atoms, mass) in enumerate(ions):
        m = np.array(mass)
        u[:, i] = (ua[:, at:at + len(atoms)] * m[None, :, None]).sum(1) / m.sum()
        at += len(atoms)
    kind = np.array([k for k, _, _, _ in ions])
    q = np.array([c for _, c, _, _ in ions])
    n = len(u)
    lags = np.arange(1, n // 2 + 1)
    msd = np.zeros((2, len(lags)))
    col = np.zeros(len(lags))
    for k, lag in enumerate(lags):
        d = u[lag:] - u[:-lag]                                # origins, ions, 3
        s = (d * d).sum(2)
        msd[0, k] = s[:, kind == 0].mean()
        msd[1, k] = s[:, kind == 1].mean()
        j = (q[None, :, None] * d).sum(1)
        col[k] = (j * j).sum(1).mean() / (q * q).sum()
    t = lags * dt
    D = np.array([fit(t, msd[0]), fit(t, msd[1])])
    vol = vol or np.mean(np.prod(box, axis=1))      # the blocks use the volume of the whole run
    f = E * E * 1e-6 / (vol * 1e-27 * KB * T)
    w = np.array([(q[kind == s] ** 2).sum() for s in (0, 1)])
    ne = f * (w * D).sum()
    coll = f * (q * q).sum() * fit(t, col)
    return ne, coll, w * D / (w * D).sum(), D, vol


def run(cli, groups, traj, path, cat, ani, dt, ions=None):
    work = os.path.dirname(groups)
    ions = ions or singles(cat, ani)
    open(groups, "w").write("atoms %d\nref %s\nsel %s\n" % (
        natoms(path), " ".join(map(str, cat)), " ".join(map(str, ani))))
    args = []
    if ions != singles(cat, ani):
        with open(os.path.join(work, "ions.txt"), "w") as h:
            for k, c, atoms, mass in ions:
                h.write("%s %g %s\n" % ("sel" if k else "ref", c,
                                        " ".join("%d %g" % am for am in zip(atoms, mass))))
        args = ["--ions", os.path.join(work, "ions.txt")]
    out = subprocess.run([cli, "--conductivity", groups, "--traj", traj, "--temperature", str(T)] + args,
                         capture_output=True, text=True).stdout.split("\n")
    get = lambda k: [l.split()[1:] for l in out if l.startswith(k + " ")][0]
    ne, nerr = map(float, get("nernst-einstein"))
    co, cerr = map(float, get("collective"))
    tr = list(map(float, get("transference")))
    warn = [l for l in out if l.startswith("warning")]
    n = len(frames(path))
    ref = conductivities(path, ions, dt, 0, n)
    check(abs(ne / ref[0] - 1) < 1e-4, "Nernst-Einstein %.5g S/m against %.5g" % (ne, ref[0]))
    check(abs(co / ref[1] - 1) < 1e-4, "collective %.5g S/m against %.5g" % (co, ref[1]))
    check(np.abs(np.array(tr) - ref[2]).max() < 1e-5, "transference %.4f %.4f against %.4f %.4f" % (tuple(tr) + tuple(ref[2])))
    b = n // 5
    blocks = np.array([conductivities(path, ions, dt, i * b, (i + 1) * b, ref[4])[:2] for i in range(5)])
    se = blocks.std(axis=0, ddof=1) / np.sqrt(5)
    check(abs(nerr / se[0] - 1) < 1e-3 and abs(cerr / se[1] - 1) < 1e-3,
          "block errors %.5g %.5g against %.5g %.5g" % (nerr, cerr, se[0], se[1]))
    return warn


def natoms(path):
    return int(open(path).read().split("\n")[1])


def synthetic(path, nc=20, frames_n=200, edge=5.0):
    rng = np.random.RandomState(5)
    n = 2 * nc
    x = rng.uniform(0, edge, (n, 3))
    with open(path, "w") as f:
        for k in range(frames_n):
            f.write("synthetic t= %.3f\n%d\n" % (float(k), n))
            for i in range(n):
                f.write("%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n" % (i + 1, "NA" if i < nc else "CL",
                        "NA" if i < nc else "CL", i + 1, *(x[i] % edge)))
            f.write("%10.5f%10.5f%10.5f\n" % (edge, edge, edge))
            common = rng.normal(0, 0.06, (nc, 3))
            s = rng.normal(0, 0.05, (n, 3))
            s[:nc] += common
            s[nc:] += 0.7 * common
            x = x + s


def molecular(path, frames_n=200, edge=5.0, nc=10, nm=10):
    """nc single-atom cations and nm anions of four atoms, written wrapped atom by atom,
    so that some ions straddle the box; the anions move as a rigid body plus some jitter."""
    rng = np.random.RandomState(9)
    arm = rng.normal(0, 0.1, (4, 3))
    c = rng.uniform(0, edge, (nc + nm, 3))
    with open(path, "w") as f:
        for k in range(frames_n):
            atoms = [c[i] for i in range(nc)]
            for i in range(nm):
                atoms += [c[nc + i] + arm[j] + rng.normal(0, 0.01, 3) for j in range(4)]
            f.write("synthetic t= %.3f\n%d\n" % (float(k), len(atoms)))
            for i, r in enumerate(atoms):
                f.write("%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n" % (i + 1, "CA", "A", i + 1, *(r % edge)))
            f.write("%10.5f%10.5f%10.5f\n" % (edge, edge, edge))
            common = rng.normal(0, 0.06, (nc, 3))
            s = rng.normal(0, 0.05, (nc + nm, 3))
            s[:nc] += common
            s[nc:nc + nm] += 0.7 * common[:nm]
            c = c + s


def main():
    if len(sys.argv) < 2 or not shutil.which("gmx"):
        return 77
    cli = os.path.abspath(sys.argv[1])
    work = tempfile.mkdtemp(dir=os.getcwd())
    try:
        subprocess.run(["gmx", "trjconv", "-f", "traj.xtc", "-s", "topol.tpr", "-o",
                        os.path.join(work, "fr.gro")], cwd=PULL, input=b"0\n",
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        names = [l[10:15].strip() for l in open(os.path.join(PULL, "conf.gro")).read().split("\n")[2:3160]]
        cat, ani = [names.index("NA")], [names.index("CL")]
        print("stored run")
        warn = run(cli, os.path.join(work, "g1.txt"), os.path.join(PULL, "traj.xtc"),
                   os.path.join(work, "fr.gro"), cat, ani, 2.0)
        check(any("too few" in w or "only 1 cations" in w for w in warn), "one ion of each: warned")
        print("synthetic run")
        syn = os.path.join(work, "syn.gro")
        synthetic(syn)
        warn = run(cli, os.path.join(work, "g2.txt"), syn, syn, list(range(20)), list(range(20, 40)), 1.0)
        check(not any("too far" in w for w in warn), "slow ions: no warning about the frame spacing")
        print("calcium chloride: charges +2 and -1")
        warn = run(cli, os.path.join(work, "g3.txt"), syn, syn, list(range(20)), list(range(20, 40)), 1.0,
                   ions=singles(list(range(20)), list(range(20, 40)), 2.0, -1.0))
        print("a four-atom anion, centre of mass")
        mol = os.path.join(work, "mol.gro")
        molecular(mol)
        masses = [14.007, 15.999, 15.999, 15.999]
        anions = [(1, -1.0, list(range(10 + 4 * i, 14 + 4 * i)), masses) for i in range(10)]
        warn = run(cli, os.path.join(work, "g4.txt"), mol, mol, list(range(10)), list(range(10, 50)), 1.0,
                   ions=singles(list(range(10)), [], 1.0, -1.0)[:10] + anions)
        #  Steps of about half the box: the paths cannot be followed.
        big = os.path.join(work, "big.gro")
        txt = open(syn).read().split("\n")
        rng = np.random.RandomState(1)
        out = []
        for l in txt:
            if len(l) >= 44 and l[5:7] in ("NA", "CL"):
                v = [(float(l[20 + 8 * k:28 + 8 * k]) + rng.uniform(0, 5)) % 5 for k in range(3)]
                l = l[:20] + "%8.3f%8.3f%8.3f" % tuple(v)
            out.append(l)
        open(big, "w").write("\n".join(out))
        o = subprocess.run([cli, "--conductivity", os.path.join(work, "g2.txt"), "--traj", big,
                            "--temperature", str(T)], capture_output=True, text=True).stdout
        check("too far apart" in o, "ions jumping across the box: warned that the frames are too far apart")
    finally:
        shutil.rmtree(work)
    return 1 if failed else 0


sys.exit(main())
