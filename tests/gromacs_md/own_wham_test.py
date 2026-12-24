#!/usr/bin/env python3
"""ecce-umbrella's own WHAM (#1146): against a potential that is known, and
against `gmx wham` where gmx is installed.

Made-up windows are drawn from exp(-(A + spring)/kT) with a fixed seed and
written as mdrun writes pullx.xvg and pullf.xvg.  `--speed N` also times N
windows of 10 ns.  All of it but the last part runs with gmx hidden."""
import argparse
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

try:
    import numpy as np
except ImportError:
    print("SKIP  no numpy")
    sys.exit(77)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import ecce_umbrella as U  # noqa: E402

FIX = os.path.join(ROOT, "tests", "apps", "fixtures", "umbrella-nacl")
CLI = os.path.join(ROOT, "scripts", "ecce_umbrella.py")
T = 310.0
KT = U.R_KJ * T
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def potential(x):
    """Two wells and a slope, kJ/mol; x in nm."""
    return 12 * np.cos(2 * math.pi * (x - 0.5) / 0.7) + 10 * (x - 0.5)


def draw(rng, k, centre, n, memory):
    """n distances from the exact distribution; neighbours in time correlated
    as exp(-1/memory), by a Gaussian series mapped through the distribution."""
    g = np.linspace(centre - 0.6, centre + 0.6, 6001)
    p = np.exp(-(potential(g) + 0.5 * k * (g - centre) ** 2) / KT)
    cdf = np.cumsum(p)
    cdf /= cdf[-1]
    z = rng.standard_normal(n)
    if memory:
        a = math.exp(-1.0 / memory)
        z[1:] *= math.sqrt(1 - a * a)
        v = z.tolist()
        for i in range(1, n):
            v[i] += a * v[i - 1]
        z = np.array(v)
    # normal distribution function from its own table; the tails beyond 6 are empty
    s = np.linspace(-6, 6, 24001)
    ncdf = np.array([0.5 * math.erfc(-v / math.sqrt(2)) for v in s.tolist()])
    return np.interp(np.interp(z, s, ncdf), cdf, g)


def window(tmp, name, x, k, centre, dt=0.1, start=0.0, pullx=True, pullf=True, mdp=None):
    d = os.path.join(tmp, name)
    os.makedirs(os.path.join(d, "Outputs"))
    t = (start + dt * np.arange(len(x))).tolist()
    for on, f, v, form in ((pullx, "pullx.xvg", x, "%.4f\t%.6g"),
                           (pullf, "pullf.xvg", k * (centre - x), "%.4f\t%.6g")):
        if on:
            with open(os.path.join(d, "Outputs", f), "w") as h:
                h.write('# made up\n@    xaxis  label "Time (ps)"\n@TYPE xy\n')
                h.write("\n".join([form % r for r in zip(t, v.tolist())]) + "\n")
    if mdp is not None:
        os.makedirs(os.path.join(d, "Inputs"))
        with open(os.path.join(d, "Inputs", "gromacs.mdp"), "w") as h:
            h.write(mdp)
    return d


def mdp(k, centre, **more):
    s = {"ref_t": "%g %g" % (T, T), "pull-coord1-k": "%g ; the spring" % k,
         "pull_coord1_init": "%g" % centre, "pull-coord1-rate": "0", "pull-coord1-start": "no"}
    s.update({k.replace("_", "-"): v for k, v in more.items()})
    return "".join("%-24s = %s\n" % r for r in s.items())


def wham(calcs, *extra, env=None):
    p = subprocess.run([sys.executable, CLI, "--json", "wham"] + list(calcs) + list(extra),
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env)
    try:
        return json.loads(p.stdout)
    except ValueError:
        return {"error": "no answer: " + p.stderr[-400:]}


def arr(v):
    return np.array([np.nan if x is None else x for x in v], dtype=float)


def levels(r):
    return np.array(r["histograms"]["counts"]).sum(0)


def exact(edges):
    """-kT ln of the mean of exp(-A/kT) in each bin."""
    g = edges[:-1, None] + (edges[1:] - edges[:-1])[:, None] * (np.arange(50) + 0.5) / 50
    return -KT * np.log(np.exp(-potential(g) / KT).mean(1))


def against_exact(r):
    x, y = arr(r["pmf_full"]["distance"]), arr(r["pmf_full"]["pmf"])
    h = x[1] - x[0]
    ok = (levels(r) >= 50) & np.isfinite(y)
    d = (y - exact(np.append(x - h / 2, x[-1] + h / 2)))[ok]
    return x[ok], d


def against_gmx(name, calcs, *extra):
    a, b = wham(calcs, *extra), wham(calcs, "--engine", "gmx", *extra)
    if "error" in a or "error" in b:
        check(False, "%s: %s" % (name, a.get("error") or b.get("error")))
        return
    kt = U.R_KJ * a["temperature"]
    ya, yb = arr(a["pmf_full"]["pmf"]) / kt, arr(b["pmf_full"]["pmf"]) / kt
    # gmx puts a made-up level where no window has data, and its zero may
    # hold such bins: compare where there are data, without a common shift
    ok = (np.minimum(levels(a), levels(b)) >= 5) & np.isfinite(ya)
    d = (ya - yb)[ok]
    worst = np.abs(d - np.median(d)).max()
    check(worst < 0.1, "%s: within 0.1 kT of gmx wham (%.4f kT over %d bins)" % (name, worst, ok.sum()))
    check(a["temperature"] == b["temperature"]
          and np.abs(arr(a["pmf_full"]["distance"]) - arr(b["pmf_full"]["distance"])).max() < 1e-4,
          "%s: the same distances and temperature" % name)
    moved = np.abs(np.array(a["histograms"]["counts"]) - np.array(b["histograms"]["counts"])).sum(1)
    # samples on the edge of a bin or of the range
    check(moved.max() <= 4, "%s: the same histograms (%d samples differ)" % (name, moved.max()))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--speed", type=int, default=6, help="windows of 10 ns to time")
    a = ap.parse_args()
    tmp = tempfile.mkdtemp(prefix="own-wham-")
    try:
        empty = os.path.join(tmp, "nothing")
        os.mkdir(empty)
        hidden = {k: v for k, v in os.environ.items() if k != "ECCE_GROMACS"}
        hidden["PATH"] = empty
        rng = np.random.default_rng(7)
        centres = [0.45 + 0.08 * i for i in range(13)]
        ks = [1500.0] * 13
        ks[5] = 4000.0
        xs = [draw(rng, k, c, 20000, 0) for k, c in zip(ks, centres)]
        calcs = [window(tmp, "w%02d" % i, x, k, c, start=100.0 * i, mdp=mdp(1, 9) if i == 3 else None)
                 for i, (x, k, c) in enumerate(zip(xs, ks, centres))]

        r = wham(calcs, "--temp", "310", "--zero", "none", env=hidden)
        check("error" not in r and r["engine"] == "own", "runs without gmx: %s" % r.get("error"))
        gone = wham(calcs, "--engine", "gmx", env=hidden)
        check("gmx" in gone.get("error", ""), "gmx is really hidden: %s" % gone.get("error"))
        x, d = against_exact(r)
        worst = np.abs(d - d.mean()).max() / KT
        check(len(d) > 150 and worst < 0.25 and d.std() / KT < 0.05,
              "the known potential: %.3f kT rms, %.3f kT at most, %d bins" % (d.std() / KT, worst, len(d)))
        s = r["springs"]
        check(all(abs(q["k"] / k - 1) < 1e-3 and abs(q["centre"] - c) < 1e-4
                  for q, k, c in zip(s, ks, centres)),
              "springs from the runs' own numbers, one stiffer, one with a wrong .mdp")
        check(not r["notes"] and not r["warnings"], "nothing to warn of: %s" % (r["notes"] + r["warnings"]))

        # the error: correlated runs, and the deviation from the known potential
        memory = 20
        off, said, tau = [], [], []
        for n in range(4):
            c = [window(tmp, "e%d_%02d" % (n, i), draw(rng, k, m, 10000, memory), k, m)
                 for i, (k, m) in enumerate(zip(ks, centres))]
            q = wham(c, "--temp", "310", "--zero", "none", "--bins", "50")
            x, y = arr(q["pmf_full"]["distance"]), arr(q["pmf_full"]["pmf"])
            h = x[1] - x[0]
            e = arr(q["pmf_full"]["error"])
            ok = np.isfinite(e) & np.isfinite(y)
            dev = (y - exact(np.append(x - h / 2, x[-1] + h / 2)))[ok]
            off += list(dev - dev.mean())
            said += list(e[ok])
            tau.append(float(re.search(r"up to ([\d.e+]+) ps$|up to ([\d.e+]+) ps\)", q["error_text"])
                             .group(2)))
        ratio = math.sqrt(np.mean(np.square(off)) / np.mean(np.square(said)))
        check(0.6 < ratio < 1.5, "the error from blocks is that of the PMF: true/said = %.2f "
              "(%.2f kJ/mol)" % (ratio, math.sqrt(np.mean(np.square(said)))))
        check(1.2 < max(tau) < 4, "correlated over 2 ps, found up to %.2f ps" % max(tau))
        b = wham(c, "--zero", "end")
        e = [v for v in b["pmf"]["error"] if v is not None]
        check(e[-1] < max(e) and b["error_text"].startswith("Error of the PMF"), "the error grows from the zero")
        check(b["temperature"] == 300 and "not known" in " ".join(b["notes"]),
              "no .mdp, no temperature: 300 K, and it is said")

        # what goes wrong
        r = wham(calcs[:5] + calcs[9:], "--temp", "310")
        check(sum("Gap between" in n for n in r["notes"]) == 1 and
              re.search(r"at 0\.(7|8)\d+ and 1\.1\d+ nm", " ".join(r["notes"])), "a gap is named: %s" % r["notes"])
        check(None in r["pmf"]["pmf"], "no PMF where no window has data")
        none = window(tmp, "none", xs[4], ks[4], centres[4], pullx=False, pullf=False)
        r = wham(calcs[:4] + [none] + calcs[4:], "--temp", "310")
        check(len(r["notes"]) == 1 and "Window 5 (none) is not used: it has no pull data" in r["notes"][0]
              and r["drift"][4] is None and len(r["histograms"]["counts"]) == 14
              and [o["from"] for o in r["overlap"]][:5] == [1, 2, 3, 4, 6], "a window without data is left out: %s" % r["notes"])
        blank = window(tmp, "blank", xs[4][:0], ks[4], centres[4])
        check("Window 1 (blank)" in " ".join(wham([blank] + calcs, "--temp", "310")["notes"]), "an empty file too")
        short = window(tmp, "short", xs[4][:500], ks[4], centres[4])
        r = wham([short] + calcs, "--temp", "310", "--begin", "60")
        check("nothing is left of it" in " ".join(r["notes"]), "a window shorter than the time left out")
        r = wham([none, blank, calcs[0]])
        check("at least two windows with data" in r.get("error", ""), "one window is not enough")
        pulled = window(tmp, "pulled", xs[4] + np.linspace(0, 0.3, 20000), ks[4], centres[4],
                        mdp=mdp(ks[4], centres[4], pull_coord1_rate="0.001"), pullx=False)
        check("its spring moves" in " ".join(wham([pulled] + calcs)["notes"]), "a pull run is no window")

        # only one of the two files
        some = [window(tmp, "f%02d" % i, x, k, c, pullx=False, mdp=mdp(k, c))
                for i, (x, k, c) in enumerate(zip(xs, ks, centres))]
        r = wham(some, "--zero", "none")
        x, d = against_exact(r)
        check(r["temperature"] == 310 and d.std() / KT < 0.05,
              "from the force and the .mdp alone, at the .mdp's temperature")
        check("ran at 310 K, and WHAM used 280 K" in " ".join(wham(some, "--temp", "280")["notes"]),
              "another temperature than the runs' is said")
        lost = window(tmp, "lost", xs[4], ks[4], centres[4], pullx=False,
                      mdp=mdp(ks[4], centres[4], pull_coord1_start="yes"))
        check("its spring is not known" in " ".join(wham([lost] + some)["notes"]), "a centre left to grompp is not guessed")

        if a.speed:
            for c in calcs + some:
                shutil.rmtree(c)
            long = []
            for i in range(a.speed):
                c = 0.45 + 0.9 * i / max(44, a.speed - 1)
                long.append(window(tmp, "l%02d" % i, draw(rng, 1500.0, c, 100001, 0), 1500.0, c))
            t0 = time.time()
            r = wham(long, "--temp", "310")
            took = time.time() - t0
            check("error" not in r and took < 5 + 0.6 * a.speed, "%d windows of 10 ns in %.1f s" % (a.speed, took))
            shutil.rmtree(tmp, ignore_errors=True)
            os.makedirs(tmp, exist_ok=True)

        nacl = [os.path.join(FIX, "w%02d" % i) for i in range(1, 7)]
        r = wham(nacl, env=hidden)
        check("error" not in r and r["temperature"] == 300, "the stored Na+ Cl- windows without gmx: %s" % r.get("error"))
        if not (shutil.which("gmx") or shutil.which("gmx_mpi")):
            print("SKIP  the comparison: no gmx")
            return 1 if fails else 77
        # windows 3 and 4 hardly share data, and one sample moves the level between them
        against_gmx("Na+ Cl-", nacl)
        against_gmx("Na+ Cl-, 100 bins", nacl, "--bins", "100")
        against_gmx("Na+ Cl-, windows 1 to 3 from 50 ps", nacl[:3], "--begin", "50")
        against_gmx("Na+ Cl-, windows 4 to 6 from 50 ps", nacl[3:], "--begin", "50", "--jacobian")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failed" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
