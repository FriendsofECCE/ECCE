#!/usr/bin/env python3
"""One Charges entry under Orbitals with a choice of method (#1554).

    tests/apps/charges_entry_test.py [--build build-cmake] [--png DIR]

calc-water-freq-g16 with Mulliken, Loewdin, CHELPG and Merz-Kollman charges
added to its Props, headless, list + detail layout.  Builder script: "plist"
prints the Properties list, "method" the shown panel and its choice,
"method NAME" chooses in it.  Checked: one row Orbitals/Charges and no row
per method; the choice lists the four in descriptor order; choosing one
shows it; the entry reopens on the method shown last; "list <old panel
name>" still opens that method; bond orders/spin moments are not under a
Charges heading.  A copy with Mulliken only opens on it.

Exit status 77 (skip) without Xvfb or the built binaries.
"""
import argparse
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import energies_groups_test as eg  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
FOUR = ["Mulliken Charges", "Löwdin Charges", "CHELPG / ESP-Fitted Charges",
        "Merz-Kollman Charges (ESP-Fitted)"]
KEYS = {"MULLIKEN": "-0.80   0.40   0.40", "LOEWDIN": "-0.50   0.25   0.25",
        "ESPFIT": "-0.70   0.35   0.35", "MKFIT": "-0.72   0.36   0.36"}


def addCharges(calc, keys):
    props = os.path.join(calc, "Props")
    head = '<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
    for key in keys:
        with open(os.path.join(props, key), "w") as f:
            f.write(head + '<vector name="%s" rowLabel="Atom" rows="3" units="e">'
                    '%s</vector>\n' % (key, KEYS[key]))
        with open(os.path.join(props, ".ecce-meta"), "a") as f:
            f.write(key + "\thttp://www.emsl.pnl.gov/ecce:mime-type\t\ttext/xml\n")


def lines(text, tag):
    tag = "BUILDER: %s " % tag
    return [l[len(tag):].strip() for l in text.splitlines() if l.startswith(tag)]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "chargesentry", {}, local=True)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    work = os.path.join(s.state, "fixtures")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    src = os.path.join(HERE, "fixtures", "calc-water-freq-g16")
    for name, keys in (("calc-water-charges", list(KEYS)),
                       ("calc-water-mulliken", ["MULLIKEN"])):
        shutil.copytree(src, os.path.join(work, name), symlinks=True)
        addCharges(os.path.join(work, name), keys)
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
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1500x950x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        extra = {"ECCE_PANEL_MODE": "detail"}

        url = eg.install(s, "calc-water-charges", work)
        text, _ = bo.runScript(s, display, env, wrappers, ["-context", url], [
            "wait 4000", "plist",
            "list Charges", "wait 1500", "method",
            "method Löwdin Charges", "wait 1500", "method",
            "list Vibrational Frequencies", "wait 1000",
            "list Charges", "wait 1500", "method",
            "list CHELPG / ESP-Fitted Charges", "wait 1500", "method",
            "quit"], png, "four", extra)
        got = lines(text, "entry")
        say("entries:\n  " + "\n  ".join(got))
        check(got.count("Orbitals/Charges") == 1, "one row Orbitals/Charges")
        check(not any(e.split("/", 1)[-1] in FOUR for e in got),
              "no row per charge method")
        check(not any(e.startswith("Charges/") for e in got),
              "no Charges heading")
        if got.count("Orbitals/Charges") == 1 and "Orbitals/MOs" in got:
            check(got.index("Orbitals/MOs") < got.index("Orbitals/Charges"),
                  "Charges comes after MOs under Orbitals")
        shown = [m.split("|") for m in lines(text, "method")]
        say("method reports: %s" % shown)
        want = [["Mulliken Charges"] + FOUR, ["Löwdin Charges"] + FOUR,
                ["Löwdin Charges"] + FOUR, ["CHELPG / ESP-Fitted Charges"] + FOUR]
        labels = ("Charges opens on the first method with the four listed",
                  "choosing Löwdin shows it",
                  "Charges reopens on the method shown last",
                  "the old panel name still opens its method")
        for i, label in enumerate(labels):
            check(len(shown) > i and shown[i] == want[i], label)

        url = eg.install(s, "calc-water-mulliken", work)
        text, _ = bo.runScript(s, display, env, wrappers, ["-context", url], [
            "wait 4000", "plist", "list Charges", "wait 1500", "method", "quit"],
            png, "one", extra)
        shown = [m.split("|") for m in lines(text, "method")]
        check(shown == [["Mulliken Charges", "Mulliken Charges"]],
              "one method: the entry opens on it (%s)" % shown)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
