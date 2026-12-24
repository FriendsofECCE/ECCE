#!/usr/bin/env python3
"""IRC Path panel, several steps joined to one path (#1147), headless.

    tests/apps/irc_join_test.py [--build build-cmake] [--png DIR]

The stored ECCE-QM IRC of tests/parsers/fixtures/ecceqm (7 points, TS in the
middle) is written as three calculations: a (as stored), b (the same path
walked from the product side: joins without turning) and c (as stored, so its
end meets the end of the path: turned round), and d (c with every energy
raised by 0.05 Eh: a gap).  The Builder opens a, the script commands ircadd
and ircpath join and export them.  Exit status 77 (skip) without Xvfb, import
or binaries.
"""

import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import irc_panel_test as ip  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = bo.check


def writeCalc(project, name, coord, energy, frames, unit="sqrt(amu)*bohr"):
    calc = os.path.join(project, name)
    shutil.rmtree(calc, ignore_errors=True)
    shutil.copytree(ip.BASE, calc, symlinks=True)
    props = os.path.join(calc, "Props")
    for n in os.listdir(props):
        if n != "ESCF":
            os.unlink(os.path.join(props, n))
    with open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w") as f:
        f.write(ip.HCN)
    for prop, vals, unit in (("IRCCOORD", coord, unit),
                             ("IRCENERGY", energy, "Hartree")):
        with open(os.path.join(props, prop), "w") as f:
            f.write(ip.vector(prop, vals, unit))
    with open(os.path.join(props, "IRCGEOM"), "w") as f:
        f.write(ip.tsvector(frames))
    return calc


def csvRows(path):
    rows = [l.split(",") for l in open(path).read().splitlines()
            if l and not l.startswith("#")]
    return rows[0], rows[1:]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(ip.REPO, "build-cmake"))
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    for tool in ("Xvfb", "import"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "ircjoin", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)

    coord, energy, frames = ip.qmPath()
    assert len(coord) == len(frames) == 7
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = os.environ.get("IRC_TEST_SCREEN", "1500x950x24")
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        a = writeCalc(project, "calc-irc-a", coord, energy, frames)
        writeCalc(project, "calc-irc-b", [-c for c in coord[::-1]], energy[::-1], frames[::-1])
        writeCalc(project, "calc-irc-c", [-c for c in coord[::-1]], energy[::-1], frames[::-1])
        writeCalc(project, "calc-irc-e", coord, energy, frames, "Point")
        writeCalc(project, "calc-irc-d", coord, [e + 0.05 for e in energy], frames)

        csv = os.path.join(s.state, "join.csv")
        lines = ["wait 6000",
                 "ircadd calc-irc-b",         # 2 steps, not turned round
                 "ircclick 5", "ircclick 6", "ircclick 7",   # across the junction
                 "ircclick 9", "irccalc 9",   # a point this calculation has no frame for
                 "ircadd calc-irc-e",         # coordinate counts points: refused
                 "ircadd calc-irc-c",         # turned round
                 "ircadd calc-irc-d",         # gap: refused
                 "ircadd calc-irc-d gap",     # gap: accepted
                 "ircpath %s" % csv,
                 "ircremove",                 # d off again
                 "ircremove", "ircremove", "ircremove",   # to one step, then nothing to remove
                 "ircpng %s" % os.path.join(s.state, "join.png"),
                 "quit"]
        text, _ = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + a + "/"],
            lines, png, "ircjoin",
            {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "IRC Path"})
        check("segmentation" not in text.lower(), "no crash in the Builder log")
        adds = re.findall(r"BUILDER: ircadd (ok|failed) steps=(\d+) marks=(.*?): (.*)", text)
        check(len(adds) == 5, "five ircadd replies (%d)" % len(adds))
        if len(adds) != 5:
            say(text[-1500:])
            return 1
        kind = adds.pop(1)
        check(kind[:2] == ("failed", "2") and "same kind" in kind[3],
              "a third step with another coordinate is refused (%s)" % (kind,))
        check(adds[0][:2] == ("ok", "2") and "Turned round" not in adds[0][3],
              "b joins without turning (%s)" % (adds[0],))
        check(adds[1][:2] == ("ok", "3") and "Turned round" in adds[1][3],
              "c is turned round (%s)" % (adds[1],))
        check(adds[2][:2] == ("failed", "3") and "Gap" in adds[2][3],
              "d is refused without gap (%s)" % (adds[2],))
        check(adds[3][:2] == ("ok", "4"), "d is joined with gap (%s)" % (adds[3],))
        check(adds[0][2].count("TS") == 2 and "Reactant" in adds[0][2] and "Product" in adds[0][2],
              "the plot names Reactant, two TS and Product (%s)" % adds[0][2])
        # Structures run on across the junction: neighbouring points differ by
        # no more than a path step does (the fit leaves no jump).
        cl = dict((m[0], [float(v) for v in m[2:]]) for m in re.findall(
            r"BUILDER: ircclick (\d+) frame=(\S+) atoms: (\S+) (\S+) (\S+) (\S+) (\S+) (\S+)", text))
        if all(k in cl for k in ("5", "6", "7")):
            d = lambda p, q: max(abs(x - y) for x, y in zip(cl[p], cl[q]))
            check(d("6", "7") <= 3 * max(d("5", "6"), 0.05),
                  "no jump in the structure across the junction (%.3f, %.3f)" % (d("5", "6"), d("6", "7")))
        else:
            check(False, "clicks across the junction gave structures")
        new = re.search(r"BUILDER: irccalc 9 url=file://(\S+)", text)
        made = os.path.join(new.group(1), "Parameters", "chemsys.mvm") if new else ""
        if check(os.path.exists(made), "a calculation is made from a point of the second step"):
            atoms = open(made).read().split("atom_list:")[1].split("attr_list")[0].split("\n")[1:3]
            got = [float(v) for a in atoms for v in a.split()[1:4]]
            check("9" in cl and max(abs(x - y) for x, y in zip(got, cl["9"])) < 1e-3,
                  "it has the structure shown at that point (%s, %s)" % (got, cl.get("9")))
        rem = re.findall(r"BUILDER: ircremove (ok|failed) steps=(\d+)", text)
        check(rem == [("ok", "3"), ("ok", "2"), ("ok", "1"), ("failed", "1")],
              "Remove last step takes the steps off one by one (%s)" % (rem,))
        if not os.path.exists(csv):
            check(False, "the CSV was written")
            return 1
        head, rows = csvRows(csv)
        check(head[4:6] == ["step", "name"], "CSV has step,name columns (%s)" % head)
        check(len(rows) > 7 and {r[4] for r in rows} == {"1", "2", "3", "4"},
              "CSV has the points of all four steps (%d rows)" % len(rows))
        check(os.path.getsize(os.path.join(s.state, "join.png")) > 1000
              if os.path.exists(os.path.join(s.state, "join.png")) else False,
              "ircpng wrote a picture")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
