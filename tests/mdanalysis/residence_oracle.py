#!/usr/bin/env python3
"""mdanalysis --residence (#483) against a plain numpy script, on the stored
NaCl-in-water run of tests/apps/fixtures/umbrella-nacl (51 frames, 2 ps apart).

The frames are read back by `gmx trjconv` as text, so the reader and the
minimum image share nothing with src/util/mdanalysis; the correlation is
written from the definition (a pair counts at t0 + k if it is in the shell at
both times and was never away for more than t* in between), not as the
program's single pass.  SKIPs (77) without gmx.

  residence_oracle.py <mdanalysis>
"""
import os
import shutil
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PULL = os.path.join(os.path.dirname(HERE), "apps", "fixtures", "umbrella-nacl", "pull")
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
        out.append((xyz, float(lines[i + 2 + n].split()[0])))
        i += n + 3
    return out


def reference(fr, names, dt, cutoff, tstar):
    ow = [i for i, n in enumerate(names) if n == "OW"]
    inside = np.zeros((len(fr), len(ow)), bool)
    for f, (xyz, edge) in enumerate(fr):
        d = xyz[ow] - xyz[0]
        d -= edge * np.round(d / edge)
        inside[f] = np.sqrt((d * d).sum(1)) < cutoff
    gstar = int(np.floor(tstar / dt + 1e-6))
    n = len(fr)
    stay, base = np.zeros(n // 2 + 1), np.zeros(n // 2 + 1)
    for j in np.nonzero(inside.any(0))[0]:
        m = inside[:, j]
        for t0 in np.nonzero(m)[0]:
            for k in range(n // 2 + 1):
                if t0 + k >= n:
                    break
                base[k] += 1
                seg = m[t0:t0 + k + 1]
                gap = best = 0
                for v in seg:
                    gap = 0 if v else gap + 1
                    best = max(best, gap)
                stay[k] += bool(m[t0 + k] and best <= gstar)
    c = stay / base
    t = np.arange(len(c)) * dt
    k = 0
    while k + 1 < len(c) and c[k + 1] >= 0.135 and c[k + 1] > 0:
        k += 1
    use = list(range(1, k + 1))
    slope = (t[use] * np.log(c[use])).sum() / (t[use] ** 2).sum()
    return c, -1 / slope, int(inside.any(0).sum())


def main():
    if len(sys.argv) < 2 or not shutil.which("gmx"):
        return 77
    cli = os.path.abspath(sys.argv[1])
    work = tempfile.mkdtemp(dir=os.getcwd())
    try:
        subprocess.run(["gmx", "trjconv", "-f", "traj.xtc", "-s", "topol.tpr", "-o",
                        os.path.join(work, "fr.gro")], cwd=PULL, input=b"0\n",
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        gro = [l for l in open(os.path.join(PULL, "conf.gro")).read().split("\n")[2:3160]]
        names = [l[10:15].strip() for l in gro[:3158]]
        fr = [(x, edge) for x, edge in frames(os.path.join(work, "fr.gro"))]
        sel = " ".join(str(i) for i, n in enumerate(names) if n == "OW")
        open(os.path.join(work, "g.txt"), "w").write("atoms %d\nref 0\nsel %s\n" % (len(names), sel))
        for cutoff, tstar in ((0.32, 0), (0.32, 4), (0.28, 2)):
            out = subprocess.run([cli, "--residence", os.path.join(work, "g.txt"), "--traj",
                                  os.path.join(PULL, "traj.xtc"), "--cutoff", str(cutoff),
                                  "--tstar", str(tstar)], capture_output=True, text=True).stdout
            c = np.array([float(l.split()[2]) for l in out.split("\n") if l.startswith("lag")])
            res = [l.split() for l in out.split("\n") if l.startswith("residence")][0]
            mol = int([l for l in out.split("\n") if l.startswith("molecules")][0].split()[1])
            ref, tau, nmol = reference(fr, names, 2.0, cutoff, tstar)
            tag = "cutoff %.2f nm, t* %g ps" % (cutoff, tstar)
            check(len(c) == len(ref) and np.abs(c - ref).max() < 1e-5,
                  "%s: C(t) over %d lags, largest difference %.2g" % (
                      tag, len(ref), np.abs(c - ref[:len(c)]).max() if len(c) else -1))
            check(res[1] == "value" and abs(float(res[2]) / tau - 1) < 1e-4,
                  "%s: residence %s ps against %.5g ps" % (tag, res[2], tau))
            check(mol == nmol, "%s: %d molecules against %d" % (tag, mol, nmol))
    finally:
        shutil.rmtree(work)
    return 1 if failed else 0


sys.exit(main())
