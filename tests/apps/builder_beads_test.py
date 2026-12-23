#!/usr/bin/env python3
"""A structure of beads in the running Builder (#1202).

A melt opens with its bonds; a molecule cannot be added to it, nor a melt to a
molecule: a message says so, the structure stays and nothing is put on the undo
list. Copy and Paste of a part of a chain works and can be undone.

    builder_beads_test.py [--build build] [--shots DIR]

Exit status 77 (skip) without Xvfb or the built Builder.
"""
import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(REPO, "tests", "launch"), os.path.join(REPO, "tests", "beads")]

import builder_edit_bugs_test as eb  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
import melt  # noqa: E402
from harness import say  # noqa: E402

check = eb.check


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--shots", help="pictures of a small and a large melt")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "beads", {}, local=True, keep=args.keep)
    for exe in bo.GUI + ("autosym", "cleansym", "genmollat"):
        if os.path.exists(os.path.join(build, exe)):
            harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    files = {"small": melt.mvm(6, 8), "large": melt.mvm(100, 50),
             "water": "title: water\ntype: molecule\nnum_atoms: 3\natom_info: symbol cart\natom_list: \n"
                      "O 0 0 0.1173\nH 0 0.7572 -0.4692\nH 0 -0.7572 -0.4692\n"
                      "num_bonds: 2\nbond_list: \n1 2 1\n1 3 1\n"}
    path = {}
    for name, text in files.items():
        path[name] = os.path.join(s.state, name + ".mvm")
        with open(path[name], "w") as h:
            h.write(text)
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        state = ["info", "undolabel"]
        for name, other, atoms in (("small", "water", 48), ("water", "small", 3)):
            log = eb.runBuilder(s, env, wrappers, "onto-" + name,
                                ["wait 3000"] + state + ["import " + path[other], "wait 500"] + state + ["quit"],
                                None, structure=path[name])
            counts = re.findall(r"BUILDER: atoms=(\d+) lattice=(\w+)", log)
            undo = re.findall(r"BUILDER: undolabel (.*)", log)
            said = re.findall(r"BUILDER: message: (.*reduced units.*)", log)
            check(counts == [(str(atoms), "yes" if name == "small" else "no")] * 2,
                  "%s onto %s: the structure stays %s" % (other, name, counts))
            check(len(undo) == 2 and undo[0] == undo[1], "and the undo list %s" % (undo,))
            check(len(said) == 1, "with a message: %s" % said[:2])
        log = eb.runBuilder(s, env, wrappers, "paste",
                            ["wait 3000", "select 1 2 3", "key viewer copy", "key viewer paste",
                             "wait 500", "info", "undo", "wait 500", "info", "quit"], None, structure=path["small"])
        counts = [a for a, _ in re.findall(r"BUILDER: atoms=(\d+) lattice=(\w+)", log)]
        nubs = re.findall(r"nubs=(\d+)", log)
        check(counts == ["51", "48"] and set(nubs) <= {"0"},
              "three beads copied and pasted, without open sites, and undone: %s nubs %s" % (counts, nubs))
        if args.shots:
            shots = os.path.abspath(args.shots)
            os.makedirs(shots, exist_ok=True)
            for name in ("small", "large"):
                lines = ["wait 4000"]
                for style, tag in (("CPK", "cpk"), ("Ball And Stick", "ball"), ("Stick", "stick")):
                    lines += ["style " + style, "viewall", "wait 1500",
                              "saveimage %s/melt-%s-%s.png 2 white" % (shots, name, tag)]
                eb.runBuilder(s, env, wrappers, "shots-" + name, lines + ["quit"], None, structure=path[name])
                check(os.path.exists(os.path.join(shots, "melt-%s-cpk.png" % name)), "pictures of the %s melt" % name)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
