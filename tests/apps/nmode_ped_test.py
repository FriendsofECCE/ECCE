#!/usr/bin/env python3
"""PED in the Composition window and the Mode column (#486), real Builder, headless.

    tests/apps/nmode_ped_test.py [--build build-cmake] [--png DIR]

N-methylacetamide (ORCA) is imported twice: with its Hessian (tests/modecomp/ped/
nma.hess, read by scripts/parsers/orca.hessian into the result HESSIAN) and
without.  With the Hessian the window and the frequency table's Mode column
must give the same two leading contributions for amide I, the window must say
it is a potential energy distribution and show the cross terms, and the
amber highlight of the C=O bond must equal the window's C=O share.  Without
it the window must say that no Hessian is stored and show the old measure.

Stored examples have NO HESSIAN until the calculation is read again (re-import
the output with its .hess file): only a freshly imported or rerun calculation
shows the PED, which is why the Hessian is written into the folder here.
Exit 77 without Xvfb or the built binaries.
"""
import argparse
import importlib.util
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
spec = importlib.util.spec_from_file_location(
    "modecomp_panel_test", os.path.join(REPO, "tests", "modecomp", "panel_test.py"))
mp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mp)
vp, bo, harness = mp.vp, mp.bo, mp.harness
failed = []
SCRIPTS = os.path.join(REPO, "scripts", "parsers")
HESS = os.path.join(REPO, "tests", "modecomp", "ped", "nma.hess")


def check(ok, text):
    if not vp.check(ok, text):
        failed.append(text)
    return ok


def addHessian(calc):
    """The HESSIAN result as the reader makes it, into a calculation folder."""
    out = subprocess.run([sys.executable, os.path.join(SCRIPTS, "orca.hessian")],
                         input=open(HESS).read(), capture_output=True, text=True, cwd=SCRIPTS).stdout
    sys.path.insert(0, os.path.join(REPO, "tests", "parsers"))
    from eccejobmonitor_sim import parse_parser_output
    recs = parse_parser_output(out)
    if not recs:
        return False
    props = os.path.join(calc, "Props")
    with open(os.path.join(props, "HESSIAN"), "w") as f:
        f.write(vp.makecalc.vector("HESSIAN", recs[-1]["flat"]))
    with open(os.path.join(props, ".ecce-meta"), "a") as f:
        f.write("HESSIAN\thttp://www.emsl.pnl.gov/ecce:mime-type\t\ttext/xml\n")
    return True


def contributions(text):
    """[(name, percent)] from "C2–O3 stretch 90 %; N4–H12 stretch 3 %"."""
    out = []
    for part in text.split("; "):
        f = part.strip().rsplit(" ", 2)
        try:
            out.append((f[0], float(f[1].replace("<", ""))))
        except (ValueError, IndexError):
            pass
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build")
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    for tool in ("Xvfb", "import"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(harness.buildtree.exe(os.path.join(build, exe)), os.X_OK):
            harness.buildtree.missing("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "nmodeped", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI + vp.SYMMETRY:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    d = {k: os.path.join(s.state, k) for k in
         ("grid1", "copy1", "high1", "table1", "grid0", "copy0", "table0")}
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1500x950x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        for name in ("nma", "nma0"):
            vp.makeCalc(project, name, mp.FIXTURE, "orca.desc", "Vibration", mp.ELEMENTS, "NMA")
        check(addHessian(os.path.join(project, "nma")), "the Hessian reader produced HESSIAN")
        base = {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Vibrational Frequencies"}
        for name, tag in (("nma", "1"), ("nma0", "0")):
            url = "file://" + os.path.join(project, name) + "/"
            extra = ({"ECCE_NMODE_HIGHLIGHT": d["high1"], "ECCE_NMODE_HIGHLIGHT_ATOMS": "2 3"}
                     if tag == "1" else {})
            env2 = dict(base, ECCE_NMODE_COMPOSITION_DUMP=os.path.join(s.state, "comp" + tag),
                        ECCE_NMODE_COMPOSITION_CH="0",
                        ECCE_NMODE_COMPOSITION_GRID=d["grid" + tag],
                        ECCE_NMODE_COMPOSITION_COPY=d["copy" + tag], **extra)
            bo.runScript(s, display, env, wrappers, ["-context", url],
                         ["wait 12000", "quit"], png, name, env2)
            env3 = dict(base, ECCE_NMODE_TABLE_DUMP=d["table" + tag])
            bo.runScript(s, display, env, wrappers, ["-context", url],
                         ["wait 8000", "quit"], png, name + "t", env3)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()

    def window(tag):
        rows, note = [], ""
        for line in open(d["grid" + tag], encoding="utf-8"):
            f = line.rstrip("\n").split("\t")
            if f[0] == "row":
                rows.append(f[1:])
            elif f[0] == "note":
                note = f[1]
        return rows, note

    def modeColumn(tag):
        col, cells = None, {}
        for line in open(d["table" + tag], encoding="utf-8"):
            f = line.rstrip("\n").split(" ", 5)
            if f[0] == "col" and len(f) > 3 and f[3] == "Mode":
                col = int(f[1])
            elif f[0] == "cell":
                cells[(int(f[1]), int(f[2]))] = f[5] if len(f) > 5 else ""
        return col, cells

    for tag in ("1", "0"):
        for k in ("grid", "copy", "table"):
            check(os.path.exists(d[k + tag]), "%s%s dumped" % (k, tag))
    if failed:
        return 1
    rows, note = window("1")
    check("otential energy distribution" in note and "cross terms" in note,
          "window states the measure and the cross terms: %s" % note)
    amide = [r for r in rows if 1700 < float(r[1]) < 2000][0]
    wc = contributions(amide[5])
    check(bool(wc) and "C2–O3" in wc[0][0] and wc[0][1] >= 80, "window: amide I is C=O: %s" % amide[5])
    check(amide[3] != "" and abs(float(amide[3])) < 100, "window has a cross-terms value (%s)" % amide[3])
    col, cells = modeColumn("1")
    row = None
    for (r, c), text in cells.items():
        if c == 0 and abs(float(text) - float(amide[1])) < 0.2:
            row = r
    check(col is not None and row is not None, "the table has the amide I row")
    if col is not None and row is not None:
        text = cells[(row, col)]
        mc = contributions(text)
        check(mc[:2] == wc[:2], "Mode column %s = window %s" % (mc, wc[:2]))
        check(len(mc) <= 2 and "…" not in text and "..." not in text,
              "Mode cell: two contributions, no ellipsis: %s" % text)
    if os.path.exists(d["high1"]):
        lines = [x.rstrip("\n").split("\t") for x in open(d["high1"], encoding="utf-8")]
        mine = [x for x in lines[1:] if x[0] == amide[0]]
        check(bool(mine) and abs(float(mine[0][1]) - wc[0][1]) < 1.0,
              "amber share of C=O (%s) is the window's (%s)" % (mine, wc[0][1]))
    rows0, note0 = window("0")
    check("No Hessian" in note0, "without a Hessian the window says so: %s" % note0)
    check(len(rows0) == len(rows), "same modes without the Hessian")
    print("%d failed" % len(failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
