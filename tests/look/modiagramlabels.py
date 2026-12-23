#!/usr/bin/env python3
"""No two texts of the MO diagram may overlap,
however low the panel, and no level may lose its name without a sign (#542).

    tests/look/modiagramlabels.py [--libdir BUILD] [--canvas-dir DIR]
                                  [--png DUMP OUT.png WxH] [dump ...]

Paints the real MoDiagramCanvas (modiagramlabels.C) from the stored diagrams
in tests/modiagram/expected and of HCN, at the heights a docked panel really has, and
takes every text's box from what was drawn.  A name counts as shown when its
text is in the picture; names folded into a "+N" are counted by their N.
wxGTK needs a display: an Xvfb of its own, never $DISPLAY.  SKIPs (77) without
Xvfb, a compiler or wx.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tests", "apps"))
import xdisplay  # noqa: E402
from modiagramheads import LIBS, out  # noqa: E402

SIZES = ((900, 170), (900, 220), (900, 300), (700, 400), (1100, 700))
FIELD = re.compile(r" (energy|irrep|label|sym|construct|pairing|occupancy|"
                   r"occupancyBeta|degeneracy|calcEnergy|calcOverlap|calcLabel|"
                   r"calcOcc|calcOccBeta|calcDeg)=(.*?)(?= [A-Za-z]+=|$)")


def levels(dump):
    """The dump's levels and links as modiagramlabels.C reads them."""
    rows, col, model = [], 0, False
    for line in open(dump, encoding="utf-8"):
        m = re.match(r"column (left|centre|right)", line)
        if m:
            col = ("left", "centre", "right").index(m.group(1))
        kind = ("L" if re.match(r"  level \d", line) else
                "X" if line.startswith("  calconly") else
                "K" if line.startswith("  link ") else None)
        if not kind:
            continue
        text = line.rstrip("\n").split(' annotation="')[0]
        if kind == "K":
            f = re.findall(r"(left|centre|right|weight)=(\S+)", text)
        else:
            f = [(k, v) for k, v in FIELD.findall(text)
                 if v != "-" or k == "construct"]
        model = model or (kind == "L" and col == 1 and " construct=" in text)
        rows.append("\t".join([kind, str(col)] + ["%s=%s" % p for p in f]))
    return rows if model else None


def judge(texts, spans, names, bars):
    """(overlapping pairs, names missing without a sign, names folded into a
    "+N" or shortened with a "(…)").  Overlaps are looked for in the whole
    picture, names in the model and computed columns; the model's construction labels are left of its bars, counted on their own."""
    pairs, lost, signed = [], [], 0
    texts = [t for t in texts if t[4].strip()]
    for i, a in enumerate(texts):
        for b in texts[:i]:
            # A sub- or superscript touches its own letter by design.
            if (min(a[0] + a[2], b[0] + b[2]) - max(a[0], b[0]) > 2 and
                    min(a[1] + a[3], b[1] + b[3]) - max(a[1], b[1]) > 3):
                pairs.append((a[4], b[4]))
    for column, (x0, x1) in spans.items():
        body = [t for t in texts if x0 - 2 <= t[0] and t[0] + t[2] <= x1 + 2]
        # A "+N" stands for the names of its own side of the bars.
        sides = [(column, body)]
        if column == "model":
            middle = bars
            sides = [("construct", [t for t in body if t[0] + t[2] <= middle]),
                     ("model", [t for t in body if t[0] + t[2] > middle])]
        for side, of in sides:
            want = names.get(side, [])
            drawn = "|" + "|".join(t[4] for t in of) + "|"
            gone = [n for n in sorted(set(want))
                    for _ in range(want.count(n) -
                                   len(re.findall("(?=%s)" % re.escape(n), drawn)))]
            folded = sum(int(m) for m in re.findall(r"\|(?:, )?\+(\d+)(?=\|)", drawn))
            folded += drawn.count("(…)")
            signed += min(folded, len(gone))
            lost += gone[folded:]
    return pairs, lost, signed


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--libdir", default=os.path.join(ROOT, "build-cmake"))
    ap.add_argument("--canvas-dir", default=os.path.join(ROOT, "src/apps/builder"))
    ap.add_argument("--png", nargs=3, metavar=("DUMP", "OUT", "WxH"))
    ap.add_argument("--levels", action="store_true",
                    help="also print where each level is drawn")
    ap.add_argument("dumps", nargs="*")
    o = ap.parse_args()
    for tool in ("g++", "wx-config", "pkg-config"):
        if not shutil.which(tool):
            print("SKIP: %s not found" % tool)
            return 77
    work = tempfile.mkdtemp(prefix="labels")
    try:
        binary = os.path.join(work, "labels")
        b = out(["nice", "-n", "19", "g++", "-std=c++17", "-o", binary,
                 os.path.join(HERE, "modiagramlabels.C"),
                 "-I" + os.path.join(ROOT, "include"), "-I" + o.canvas_dir] +
                out(["wx-config", "--cxxflags"]).stdout.split() +
                ["-L" + o.libdir, "-Wl,-rpath," + o.libdir, "-Wl,--start-group"] +
                ["-l" + l for l in LIBS] + ["-Wl,--end-group"] +
                out(["wx-config", "--libs", "core,base,adv,html,aui,gl"]).stdout.split() +
                ["-lxerces-c"] + out(["pkg-config", "--libs", "hdf5"]).stdout.split() +
                ["-lssh", "-lmosquitto", "-lssl", "-lcrypto"] +
                out(["pkg-config", "--libs", "gtk+-3.0"]).stdout.split())
        if b.returncode:
            print(b.stderr[-3000:])
            return 1
        with xdisplay.Display() as display:
            env = display.env(dict(os.environ, HOME=work, ECCE_HOME=ROOT,
                                   ECCE_REALUSERHOME=work))
            return check(o, work, binary, env)
    except xdisplay.DisplayUnavailable as e:
        print("SKIP: no test display: %s" % e)
        return 77
    finally:
        shutil.rmtree(work, ignore_errors=True)


def check(o, work, binary, env):
    data = os.path.join(work, "levels")

    def run(rows, args):
        with open(data, "w", encoding="utf-8") as f:
            f.write("\n".join(rows) + "\n")
        r = out([binary, data] + args, env=env, timeout=120)
        if r.returncode:
            print("exit %d %s" % (r.returncode, r.stderr[-800:]))
            sys.exit(1)
        return r.stdout

    if o.png:
        dump, path, size = o.png
        run(levels(dump), [path] + size.split("x"))
        return 0
    status = 0
    total = {}
    stored = glob.glob(os.path.join(ROOT, "tests/modiagram/expected/*.dump"))
    stored += glob.glob(os.path.join(HERE, "modiagramlabels-*.dump"))
    for dump in o.dumps or sorted(stored):
        rows = levels(dump)
        if not rows:
            continue
        args = []
        for w, h in SIZES:
            args += [os.path.join(work, "%dx%d.svg" % (w, h)), str(w), str(h)]
        texts, spans, names, bars = {}, {}, {}, {}
        for line in run(rows, args).splitlines():
            p = line.split("\t")
            size = os.path.basename(p[1])[:-4] if len(p) > 1 else ""
            if p[0] == "TEXT":
                texts.setdefault(size, []).append(tuple(int(v) for v in p[2:6]) + (p[6],))
            elif p[0] == "SPAN":
                spans.setdefault(size, {})[p[2]] = (int(p[3]), int(p[4]))
            elif p[0] == "BARS":
                bars[size] = int(p[2])
            elif p[0] == "LEVEL":
                names.setdefault(size, {}).setdefault(p[2], []).append(p[4])
                if o.levels:
                    print("LEVEL", os.path.basename(dump), size, *p[2:])
        for w, h in SIZES:
            size = "%dx%d" % (w, h)
            pairs, lost, signed = judge(texts[size], spans[size], names[size], bars[size])
            t = total.setdefault(size, [0, 0, 0, 0])
            t[0] += len(pairs)
            t[1] += 1 if pairs else 0
            t[2] += len(lost)
            t[3] += signed
            if pairs or lost:
                status = 1
                print("FAIL %-28s %-9s %3d overlaps %s, %d names gone %s" % (
                    os.path.basename(dump)[:-5], size, len(pairs), pairs[:4],
                    len(lost), lost[:4]))
    for size, (n, d, g, f) in total.items():
        print("%-9s %d overlapping pairs in %d diagrams, %d names gone without a sign, "
              "%d with one" % (size, n, d, g, f))
    return status


if __name__ == "__main__":
    sys.exit(main())
