#!/usr/bin/env python3
"""
Bond Orders panel table (#1569), opened at 1366 x 768 on the General
Chemistry diatomics He2_cation_paired_orbitals and O2_paired_orbitals:

- every column is at least as wide as its widest text ("He1-He2" whole);
- the headers are Atoms, "Distance (Å)" and Order;
- the distance has three decimals and the order two (He1-He2 1.060 0.51);
- no cell looks edited or selected when the panel opens.

Same installed tree and isolation as bond_order_numbers_test.py.  Exit 77
(skip) without an install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import isolate                # noqa: E402
import orca_mo_test as base   # noqa: E402
import xdisplay               # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))
EX = os.path.join(REPO, "data", "client", "examples", "genchem",
                  "molecular-orbitals-of-diatomics")
CASES = [
    ("He2_cation_paired_orbitals",
     "ecceqm-He2_cation_paired_orbitals/stored/He2_cation_paired_orbitals"),
    ("O2_paired_orbitals", "ecceqm-O2_paired_orbitals/stored/O2_paired_orbitals"),
]
SCRIPT = """wait 3000
gridstate Bond Orders
quit
"""
# A cell's text is drawn inside a few pixels of margin on each side.
MARGIN = 4


def stored(calc):
    """[(pair, distance, order)] of the stored table."""
    text = open(os.path.join(calc, "Props", "BONDORDER")).read()
    names = re.search(r'rowLabels="([^"]*)"', text).group(1).split()
    values = [float(x) for x in re.search(r"<table[^>]*>([^<]*)<", text).group(1).split()]
    return [(name, values[2 * k], values[2 * k + 1]) for k, name in enumerate(names)]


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
    try:
        proc.wait(timeout=240)
    except subprocess.TimeoutExpired:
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
    work = tempfile.mkdtemp(prefix="bondtable-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1366x768x24"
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
            log = run(display, url, os.path.join(work, name))
            cols = re.findall(r"BUILDER: gridcol (\d+) width=(\d+) need=(\d+) label=(.*)", log)
            rows = re.findall(r"BUILDER: gridrow \d+ (.*)", log)
            look = re.search(r"BUILDER: gridlook editable=(\d) editor=(\d) selected=(\d) "
                             r"cursorbox=(\d)", log)
            check(bool(cols) and look is not None, "%s: the panel's table was found" % name)
            if not cols or look is None:
                print(log[-1500:])
                continue
            labels = [c[3].strip() for c in cols]
            check(labels == ["Atoms", "Distance (Å)", "Order"],
                  "%s: headers Atoms, Distance (Å), Order (got %s)" % (name, labels))
            narrow = ["%s: %s < %s+%d" % (lab, w, n, MARGIN)
                      for (_c, w, n, _l), lab in zip(cols, labels) if int(w) < int(n) + MARGIN]
            check(not narrow, "%s: every column holds its text %s" % (name, narrow or ""))
            expect = ["%s|%.3f|%.2f" % row for row in want]
            check(rows == expect, "%s: rows %s (want %s)" % (name, rows, expect))
            if name.startswith("He2"):
                check(rows[:1] == ["He1-He2|1.060|0.51"], "He2+: the row reads He1-He2 1.060 0.51")
            editable, editor, selected, box = (int(x) for x in look.groups())
            check(not editor and not selected and not box,
                  "%s: no cell looks edited or selected on opening "
                  "(editable=%d editor=%d selected=%d cursorbox=%d)"
                  % (name, editable, editor, selected, box))
            check(not editable, "%s: the table is read-only" % name)
    shutil.rmtree(work, ignore_errors=True)
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
