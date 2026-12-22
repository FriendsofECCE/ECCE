#!/usr/bin/env python3
"""The Options fold of the Diffraction pane (#1223), headless.

    tests/apps/diffraction_options_fold_test.py [--build build-cmake] [--png DIR]

Folded by default, opens in the pane, keeps its settings while folded, moves
with the pattern to the Pattern window, is remembered, a changed setting
redraws the pattern, and no view has a setting cut off in a narrow pane, also
at GDK_SCALE=2.  Screenshots go to BUILD/fold-shots unless --png says otherwise.
"""
import argparse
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
import packing_cells_test as pc  # noqa: E402
import scan_options_fold_test as fold  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
NACL = os.path.join(REPO, "data", "client", "examples", "genchem", "diffraction",
                    "qe-nacl_powder", "nacl_powder.pwout")
PANEL = "Diffraction"
#  The View, Source and Pattern row does not wrap: at 320 px its end is outside.
BAR = "Pattern"
#  The script's view numbers, and a setting only that view has.
VIEWS = ((1, "powder", "Peak width"), (4, "debye", "Thermal smearing"), (0, "fibre", "Fibre length"),
         (2, "crystal", "Layer number"), (3, "frame", "Detector distance"))


def case(ses, png, scale):
    s, display, env, wrappers = ses
    shutil.copy(os.path.join(REPO, "scripts", "ecce_xrd.py"), os.path.join(s.home, "bin", "ecce-xrd"))
    os.chmod(os.path.join(s.home, "bin", "ecce-xrd"), 0o755)
    url = pc.importExample(s, env, wrappers, NACL)
    if not check(bool(url), "NaCl example imports"):
        return
    extra = {"ECCE_PANEL_MODE": "detail"}
    ask = "paneoptions state " + PANEL
    prefix = "xrdfold-x" + scale
    csv = [os.path.join(png, "%s-%d.csv" % (prefix, i)) for i in range(2)]
    export = ["xrd export %s %s" % (c[:-3] + "pattern.png", c) for c in csv]
    lines = ["wait 3000", "background 1 1 1", "list Diffraction", "wait 1500", "xrd wait", ask,
             "shot folded"] + fold.layoutLines(PANEL) + [
             export[0], "xrd set width 0.5", "wait 1200", "xrd wait", export[1], ask,
             "xrd options", ask, "wait 500", "shot open",
             "xrd set width 0.7", "wait 1200", "xrd wait", "xrd state",
             "xrd breakout 1", "wait 800", "xrd state", "shot window", "xrd breakout 0", "wait 300", ask]
    for number, name, _ in VIEWS:
        lines += ["xrd set view %d" % number, "wait 1200", "xrd wait", "shot " + name] + \
            fold.layoutLines(PANEL)
    lines += ["xrd set view 1", "wait 1200", "xrd wait", "xrd defaults", "wait 1200", "xrd wait", ask,
              "xrd close-options", ask, "xrd options", "quit"]
    text, taken = bo.runScript(s, display, env, wrappers, ["-context", url], lines, png, prefix, extra)
    check("refused:" not in text and "no Options fold" not in text and "unknown xrd" not in text,
          "hooks answer")
    check(len(taken) == 3 + len(VIEWS), "screenshots taken")
    st, lay = fold.states(text, PANEL), fold.layouts(text, PANEL)
    check([o for o, _ in st] == ["0", "0", "1", "1", "1", "0"],
          "folded by default, opens and closes in the pane (%s)" % [o for o, _ in st])
    check(re.search(r"BUILDER: xrd: view=.* docked=0 .* options=1", text) is not None,
          "the Pattern window keeps the fold open")
    width = [re.search(r"FWHM[^=]*=([^;]*);", v) for _, v in st]
    width = [m.group(1) if m else None for m in width]
    check(width == ["0.1", "0.5", "0.5", "0.7", "0.1", "0.1"],
          "a setting keeps its value folded, open and moved; Restore Defaults resets it (%s)" % width)
    check(all(os.path.isfile(c) for c in csv) and open(csv[0]).read() != open(csv[1]).read(),
          "a setting changed while folded redraws the pattern")
    n = len(fold.SIZES)
    check(len(lay) == n * (1 + len(VIEWS)), "every view laid out")
    fold.checkLayouts(lay[:n], "folded", BAR)
    for i, (_, name, setting) in enumerate(VIEWS):
        part = lay[n * (i + 1):n * (i + 2)]
        fold.checkLayouts(part, name, BAR)
        check(bool(part) and all(setting in shown and "Restore Defaults" in shown
                                 for _, _, shown, _ in part), "%s: its settings are shown" % name)
    if lay:
        check("Restore Defaults" not in lay[0][2], "no settings shown while folded")
    text, _ = bo.runScript(s, display, env, wrappers, ["-context", url],
                           ["wait 3000", "list Diffraction", "wait 1500", "xrd wait", ask,
                            "xrd close-options", "quit"], png, prefix + "-again", extra)
    st = fold.states(text, PANEL)
    check(bool(st) and st[0][0] == "1", "the next Builder opens it unfolded")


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
    for scale, screen in (("1", "1366x768x24"), ("2", "2732x1536x24")):
        with fold.session(build, "xrdfold" + scale, screen, png) as ses:
            ses[2]["GDK_SCALE"] = scale
            case(ses, png, scale)
    say("screenshots: " + png)
    say("FAILED: " + "; ".join(bo.failures) if bo.failures else "PASSED")
    return 1 if bo.failures else 0


if __name__ == "__main__":
    sys.exit(main())
