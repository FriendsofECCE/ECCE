#!/usr/bin/env python3
"""The Options fold of the Relaxed Scan and IRC Path panels (#1232), headless.

    tests/apps/scan_options_fold_test.py [--build build-cmake] [--png DIR]

Folded by default, opens, is remembered by the next Builder, the controls in it
work and keep their values while folded, and nothing is cut off in a narrow
pane, also at GDK_SCALE=2.  Screenshots go to BUILD/fold-shots unless --png
says otherwise.  Exit status 77 (skip) without Xvfb.
"""
import argparse
import contextlib
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
EXAMPLES = os.path.join(REPO, "data", "client", "examples", "organic")
SCAN = os.path.join(EXAMPLES, "conformations", "ecceqm-butane-scan", "stored", "butane_scan")
IRC = os.path.join(EXAMPLES, "reactions", "orca-sn2_irc", "stored", "sn2_irc")
#  Pane sizes: narrow, the default column, and a wide float.
SIZES = ((320, 560), (420, 450), (900, 700))


def states(text, panel):
    """[(open, "Label=value; ..."), ...] of the "paneoptions" answers."""
    return re.findall(r"BUILDER: paneoptions %s: open=(\d) ?(.*)" % panel, text)


def layouts(text, panel):
    """[(fold height, plot height, shown, cut), ...] of "paneoptions layout"."""
    return [(int(a), int(b), c, d) for a, b, c, d in re.findall(
        r"BUILDER: paneoptions layout %s: fold=(\d+) inside=\d+ plot=(\d+) "
        r"shown=\[(.*)\] cut=\[(.*)\]" % panel, text)]


def layoutLines(panel):
    return ["paneoptions layout %d %d %s" % (w, h, panel) for w, h in SIZES]


def checkLayouts(found, what, narrow=None):
    """narrow: a control outside the fold that is known not to fit the first size."""
    check(len(found) == len(SIZES), "%s: every pane size laid out" % what)
    for (w, h), (fold, plot, _, cut) in zip(SIZES, found):
        say("%s at %dx%d: fold %d px, plot %d px" % (what, w, h, fold, plot))
        if narrow and w == SIZES[0][0]:
            cut = re.sub(r"%s\([^)]*\),?" % narrow, "", cut)
        check(cut == "", "%s at %dx%d: nothing cut off %s" % (what, w, h, cut))


@contextlib.contextmanager
def session(build, tag, screen, png):
    """Isolated services, wrappers and an Xvfb; yields (s, display, env, wrappers)."""
    import xdisplay
    s = harness.Session(build, tag, {}, local=True)
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    try:
        if not s.services(True):
            raise RuntimeError("the isolated services did not start")
        xdisplay.SCREEN = screen
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        yield s, display, env, wrappers
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()


def panelCase(ses, png, panel, stored, prefix, changes, inside, always):
    """changes: script lines and the "Label=value" each must leave behind."""
    s, display, env, wrappers = ses
    project = os.path.join(s.localData(), "users", "local", "qm")
    os.makedirs(project, exist_ok=True)
    shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
    calc = os.path.join(project, prefix)
    shutil.rmtree(calc, ignore_errors=True)
    shutil.copytree(stored, calc, symlinks=True)
    argv = ["-context", "file://" + calc + "/"]
    extra = {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": panel}
    ask = "paneoptions state " + panel
    lines = (["wait 6000", "background 1 1 1", ask, "shot folded"] + layoutLines(panel) +
             [c for c, _ in changes] + [ask, "paneoptions open " + panel, "wait 500",
              "shot open"] + layoutLines(panel) +
             ["paneoptions close " + panel, "paneoptions open " + panel, "quit"])
    text, taken = bo.runScript(s, display, env, wrappers, argv, lines, png, prefix, extra)
    check("refused:" not in text and "no Options fold" not in text, panel + ": hooks answer")
    check(len(taken) == 2, panel + ": screenshots taken")
    st, lay = states(text, panel), layouts(text, panel)
    check([o for o, _ in st] == ["0", "0", "1", "0", "1"],
          "%s: folded by default, opens and closes (%s)" % (panel, [o for o, _ in st]))
    if len(st) == 5:
        for _, want in changes:
            check(want not in st[0][1] and want in st[1][1],
                  "%s: %s set while folded" % (panel, want))
        check(len({v for _, v in st[1:]}) == 1,
              "%s: values survive opening and closing (%s)" % (panel, st[1:]))
    n = len(SIZES)
    checkLayouts(lay[:n], panel + " folded")
    checkLayouts(lay[n:], panel + " open")
    if len(lay) == 2 * n:
        shut, opened = lay[0][2], lay[n][2]
        check(not any(c in shut for c in inside) and all(c in opened for c in inside),
              "%s: the less-used controls only when open (%s | %s)" % (panel, shut, opened))
        check(all(c in shut and c in opened for c in always),
              "%s: the main controls always" % panel)
        check(all(a[1] >= b[1] >= 60 for a, b in zip(lay, lay[n:])),
              "%s: the plot keeps a usable height" % panel)
    text, _ = bo.runScript(s, display, env, wrappers, argv, ["wait 6000", ask,
                           "paneoptions close " + panel, "quit"], png, prefix + "-again", extra)
    st = states(text, panel)
    check(bool(st) and st[0][0] == "1", panel + ": the next Builder opens it unfolded")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    png = os.path.abspath(args.png or os.path.join(build, "fold-shots"))
    if not shutil.which("Xvfb") or not shutil.which("import"):
        harness.skip("Xvfb/import missing")
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    for scale, screen in (("1", "1500x950x24"), ("2", "3000x1900x24")):
        with session(build, "scanfold" + scale, screen, png) as ses:
            ses[2]["GDK_SCALE"] = scale
            panelCase(ses, png, "Relaxed Scan", SCAN, "scanfold-x" + scale,
                      [("scanzero largest", "Zero:=Largest coordinate"),
                       ("scanlayout multiples", "Small multiples=1")],
                      ("Compare...", "Clear comparisons", "Counterpoise single points",
                       "Export...", "Join", "Energy unit:", "Zero:"),
                      ("New calculation from this point", "Show"))
            panelCase(ses, png, "IRC Path", IRC, "ircfold-x" + scale, [],
                      ("Energy unit:", "Export .csv..."), ("New calculation...", "Show"))
    say("screenshots: " + png)
    say("FAILED: " + "; ".join(bo.failures) if bo.failures else "PASSED")
    return 1 if bo.failures else 0


if __name__ == "__main__":
    sys.exit(main())
