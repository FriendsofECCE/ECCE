#!/usr/bin/env python3
"""ecce-umbrella wham: the time left out counts from each window's own start,
and the drift of each window's distance (#1503).

Made-up windows: a known drift, and the stored Na+ Cl- windows with their
clocks moved.  A clock must change nothing.  Without gmx only the parts that
need none are run (exit 77 if those pass)."""
import csv
import io
import json
import math
import os
import random
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import ecce_umbrella as U  # noqa: E402

FIX = os.path.join(ROOT, "tests", "apps", "fixtures", "umbrella-nacl")
CLI = os.path.join(ROOT, "scripts", "ecce_umbrella.py")
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        fails.append(what)


def xvg(path, rows):
    with open(path, "w") as h:
        h.write('# made up\n@    xaxis  label "Time (ps)"\n@TYPE xy\n')
        for t, v in rows:
            h.write("%.4f\t%.6g\n" % (t, v))


def window(tmp, name, start, dist, n=2001, dt=1.0):
    d = os.path.join(tmp, name)
    os.makedirs(d)
    xvg(os.path.join(d, "pullx.xvg"), [(start + i * dt, dist(i * dt)) for i in range(n)])
    return d


def wham(calcs, *extra):
    extra = list(extra)
    text = "--csv" in extra
    if text:
        extra.remove("--csv")
    p = subprocess.run([sys.executable, CLI, "--csv" if text else "--json", "wham"] + calcs +
                       ["--temp", "300", "--bins", "100"] + extra,
                       stdout=subprocess.PIPE, text=True)
    return p.stdout if text else json.loads(p.stdout)


def main():
    tmp = tempfile.mkdtemp(prefix="wham-begin-")
    try:
        rnd = random.Random(1)
        noise = [rnd.gauss(0, 0.03) for _ in range(2001)]
        still = window(tmp, "still", 0, lambda t: 0.6 + noise[int(t)])
        d = U.window_drift(still, 0)
        check(abs(d["mean"] - 0.6) < 0.003 and abs(d["spread"] - 0.03) < 0.002
              and not d["moving"], "a settled window: mean, spread, not moving")
        # 0.2 nm in the first 500 ps, then settled at 0.85 nm
        settle = lambda t: 0.85 - 0.2 * max(0.0, 1 - t / 500) + 0.2 * noise[int(t)]
        for start in (0.0, 5000.0, -100.0):
            w = window(tmp, "settle%g" % start, start, settle)
            check(abs(U.window_drift(w, 0)["shift"] - 0.05) < 0.002, "the shift is 0.05 nm")
            d = U.window_drift(w, 500)
            check(d["time"] == 1500 and abs(d["shift"]) < 0.002 and not d["moving"],
                  "start %g ps: settled once the first 500 ps are left out" % start)
        ramp = window(tmp, "ramp", 300, lambda t: 0.80 + 0.1 * t / 2000)
        d = U.window_drift(ramp, 0)
        check(d["moving"] and abs(d["shift"] - 0.05) < 1e-3
              and abs(d["spread"] - 0.1 / math.sqrt(12)) < 1e-3, "a steady drift is moving")
        check(U.moving_sentence([d, None]) == "Window at 0.85 nm is still moving: run it longer "
              "or leave out its beginning", "one plain sentence")
        check(U.moving_sentence([None]) == "", "no sentence when nothing moves")
        check(U.window_drift(tmp, 0) is None, "a window without distances has no drift")

        gmx = shutil.which("gmx") or shutil.which("gmx_mpi")
        if not gmx:
            print("SKIP  the WHAM part: no gmx")
            return 1 if fails else 77
        plain, moved = [], []
        for i in range(1, 7):
            src = os.path.join(FIX, "w%02d" % i)
            t, f = U.GA.read_xvg(os.path.join(src, "pullf.xvg"))[0][:2]
            for calcs, name, start in ((plain, "p", 0.0), (moved, "m", 40.0 * i)):
                c = os.path.join(tmp, "%s%02d" % (name, i))
                os.makedirs(c)
                shutil.copy(os.path.join(src, "topol.tpr"), c)
                xvg(os.path.join(c, "pullf.xvg"), [(a - t[0] + start, b) for a, b in zip(t, f)])
                xvg(os.path.join(c, "pullx.xvg"), [(a - t[0] + start, 0.2 + 0.05 * i) for a in t])
                calcs.append(c)
        half = 0.5 * (t[-1] - t[0])
        counts = lambda r: [sum(h) for h in r["histograms"]["counts"]]
        a, b, c = wham(plain), wham(plain, "--begin", str(half)), wham(moved, "--begin", str(half))
        check(all(0.45 < y / x < 0.55 for x, y in zip(counts(a), counts(b))),
              "half of each window is left out")
        check(counts(b) == counts(c) and b["pmf"] == c["pmf"],
              "the same PMF and histograms with every clock moved")
        check(counts(wham(moved)) == counts(a), "nothing is left out by default")
        r = wham(moved, "--begin", "1e6")
        check("nothing is left" in r.get("error", ""), "more than the run: %s" % r.get("error"))
        check("error" in wham(moved, "--begin", "-1"), "a negative time is refused")
        rows = list(csv.DictReader(io.StringIO(wham(moved, "--csv", "--begin", str(half)))))
        check(len(rows) >= 100 and [x["window"] for x in rows[:7]] == list("123456") + [""]
              and abs(float(rows[0]["mean_nm"]) - 0.25) < 1e-6
              and float(rows[5]["left_out_ps"]) == half and rows[0]["still_moving"] == "0",
              "the .csv has each window's mean, spread, shift and the time left out")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failed" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
