#!/usr/bin/env python3
"""
Bond Orders panel, "Show on the bonds in the Viewer" (#576): off when the
panel opens, one number with two decimals per bond when ticked, the numbers
follow the camera, and unticking or closing the panel takes them away.  A
number that would cover an atom's middle or another number is left out: the
test works out from the structure which ones those are.

    ECCE_BONDORDER_PNG=<dir>   also copy the window pictures there

Same installed tree and isolation as bond_dipoles_test.py.  Exit 77 (skip)
without an install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import isolate                # noqa: E402
import orca_mo_test as base   # noqa: E402
import xdisplay               # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))
EX = os.path.join(REPO, "data", "client", "examples")
CASES = [
    ("benzene", "organic/bonding-in-hydrocarbons/orca-benzene/stored/benzene"),
    ("amide", "spectroscopy/amides-and-peptides/orca-n_methylacetamide/stored/n_methylacetamide"),
]
SCRIPT = """wait 3000
background 1 1 1
viewall
wait 1000
bondnumbers
shot before
viewer Bond Orders
wait 1000
bondnumbers
shot on
labels element
wait 1000
bondnumbers
shot labels
labels none
rotate 40
wait 1000
bondnumbers
shot turned
rotate -40
wait 500
viewer Bond Orders
wait 1000
bondnumbers
shot off
viewer Bond Orders
wait 500
bondnumbers
property Bond Orders
wait 1000
bondnumbers
shot closed
quit
"""


def stored(calc):
    """{(i, j): order} of the stored table, atoms from 1."""
    text = open(os.path.join(calc, "Props", "BONDORDER")).read()
    names = re.search(r'rowLabels="([^"]*)"', text).group(1).split()
    values = [float(x) for x in re.search(r"<table[^>]*>([^<]*)<", text).group(1).split()]
    return {tuple(int(n) for n in re.findall(r"\d+", name)): values[2 * k + 1]
            for k, name in enumerate(names)}


def onScreen(xyz, numbers):
    """Window position of every atom, and the largest misfit: the unturned
    camera, fitted to the numbers written on the middles of their bonds."""
    best = None
    for distance in np.arange(xyz[:, 2].max() + 2, xyz[:, 2].max() + 80, 0.1):
        w = 1/(distance - xyz[:, 2])
        rows, seen = [], []
        for i, j, x, y in numbers:
            for k, value in ((0, x), (1, y)):
                rows.append([(xyz[i, k]*w[i] + xyz[j, k]*w[j])/2, (w[i] + w[j])/2*(k == 0),
                             (w[i] + w[j])/2*(k == 1), k == 0, k == 1])
                seen.append(value)
        rows, seen = np.array(rows, float), np.array(seen, float)
        c = np.linalg.lstsq(rows, seen, rcond=None)[0]
        off = np.abs(rows @ c - seen).max()
        if best is None or off < best[1]:
            best = np.column_stack([c[0]*xyz[:, 0]*w + c[1]*w + c[3],
                                    c[0]*xyz[:, 1]*w + c[2]*w + c[4]]), off
    return best


def misplaced(xyz, bonds, on):
    """The bonds whose number breaks the rule of BondNumbers::place(), with
    two pixels of doubt at the limits; None if the camera was not found."""
    at = {(int(a) - 1, int(b) - 1): (int(x), int(y)) for a, b, _v, x, y in on}
    atoms, off = onScreen(xyz, [k + v for k, v in at.items()])
    if off > 1.5:
        return None

    def room(point, others, width, height):
        """> 0: pixels free to the nearest of OTHERS; < 0: covered by that much."""
        return min((max(abs(point[0] - x) - width, abs(point[1] - y) - height)
                    for x, y in others), default=1e3)

    wrong = []
    for i, j in ((a - 1, b - 1) for a, b in bonds):
        shown = (i, j) in at
        middle = (atoms[i] + atoms[j])/2
        # A number with its rim is 40 x 14 pixels, 9 more to an atom's middle.
        free = min(room(middle, atoms, 29, 16),
                   room(middle, [p for k, p in at.items() if k != (i, j)], 40, 14))
        if free < -2 if shown else free > 2:
            wrong.append("%d-%d %s, room %.0f" % (i + 1, j + 1, "shown" if shown else "left out", free))
    return wrong


def capture(display, png):
    best = None
    for wid, _t in display.windows():
        info = subprocess.run(["xwininfo", "-display", display.name, "-id", wid],
                              capture_output=True, text=True).stdout
        g = [int(x) for x in re.findall(
            r"(?:Absolute upper-left [XY]|Width|Height):\s+(-?\d+)", info)]
        if len(g) == 4 and (best is None or g[2] * g[3] > best[2] * best[3]):
            best = g
    argv = ["import", "-display", display.name, "-window", "root"]
    if best:
        argv += ["-crop", "%dx%d+%d+%d" % (best[2], best[3], best[0], best[1]), "+repage"]
    subprocess.run(argv + [png], check=False)


def run(display, url, out):
    os.makedirs(out)
    script = os.path.join(out, "script")
    with open(script, "w") as handle:
        handle.write(SCRIPT)
    log = os.path.join(out, "builder.log")
    env = display.env()
    env.update(ECCE_BUILDER_SCRIPT=script, ECCE_OPEN_PANEL="Bond Orders",
               ECCE_TRANSPARENCY_FALLBACK_MS="0")
    proc = subprocess.Popen([os.path.join(apps.WRAPPERS, "ecce-builder"), "-context", url],
                            env=env, stdout=open(log, "w"), stderr=subprocess.STDOUT,
                            start_new_session=True)
    deadline = time.time() + 300
    try:
        while time.time() < deadline and proc.poll() is None:
            for ready in [f for f in os.listdir(out) if f.endswith(".ready")]:
                time.sleep(1.5)
                capture(display, os.path.join(out, ready[:-6] + ".png"))
                os.unlink(os.path.join(out, ready))
                open(os.path.join(out, ready[:-6] + ".go"), "w").close()
            time.sleep(0.3)
    finally:
        if proc.poll() is None:
            os.killpg(proc.pid, 9)
    return open(log, errors="replace").read()


def main():
    if "ECCE_TEST_WRAPPERS" not in os.environ:
        print("SKIP: set ECCE_TEST_HOME and ECCE_TEST_WRAPPERS to a private install")
        return 77
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    pngdir = os.environ.get("ECCE_BONDORDER_PNG")
    work = tempfile.mkdtemp(prefix="bondorder-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1700x1000x24"
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what), flush=True)
        if not ok:
            failures.append(what)

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        for name, rel in CASES:
            url = base.makeCalc(data, name, source=os.path.join(EX, rel))
            want = stored(url[len("file://"):].rstrip("/"))
            out = os.path.join(work, name)
            log = run(display, url, out)
            if pngdir:
                os.makedirs(pngdir, exist_ok=True)
                for f in os.listdir(out):
                    if f.endswith(".png"):
                        shutil.copy(os.path.join(out, f), os.path.join(pngdir, name + "-" + f))
            seen = [re.findall(r"^(\d+)-(\d+) (\S+) at (-?\d+),(-?\d+)$", block, re.M)
                    for block in re.findall(r"BUILDER: bondnumbers\n(.*?)bondnumbers end", log, re.S)]
            check(len(seen) == 7, "%s: the script ran to its end" % name)
            if len(seen) != 7:
                print(log[-1500:])
                continue
            before, on, labelled, turned, off, again, closed = seen
            check(not before, "%s: nothing is drawn when the panel opens" % name)
            mvm = open(os.path.join(EX, rel, "Parameters", "chemsys.mvm")).read()
            xyz = np.array([[float(v) for v in m] for m in re.findall(
                r"^[A-Z][a-z]? +(-?\d+\.\d+) +(-?\d+\.\d+) +(-?\d+\.\d+)", mvm, re.M)])
            wrong = misplaced(xyz, want, on) if len(on) > 5 else None
            check(wrong == [], "%s: %d numbers on %d bonds, left out only where one would cover "
                  "an atom or another number %s" % (name, len(on), len(want), wrong or ""))
            check(all("%.2f" % want[(int(a), int(b))] == v for a, b, v, _x, _y in on + turned),
                  "%s: they are the stored orders with two decimals" % name)
            check(labelled == on, "%s: the atoms' labels change nothing" % name)
            check(turned and turned != on, "%s: they follow the camera" % name)
            check(not off, "%s: gone when the box is unticked" % name)
            check(again == on, "%s: back when it is ticked again" % name)
            check(not closed, "%s: gone when the panel is closed" % name)
    shutil.rmtree(work, ignore_errors=True)
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
