#!/usr/bin/env python3
"""One hydrogen-bond rule (#693): the Contacts table lists what View >
Hydrogen Bonds draws, and ecce-contacts agrees.  Real Builder, headless.

    tests/apps/contacts_hbond_rule_test.py [--build build-cmake] [--keep]

A calculation holds three hydrogen bonds in a 12 Å cubic cell, each one the
old table missed: O-H...O with H...A 2.24 Å (D...A 3.2 Å, 0 degrees), N-H...S
(D...A 3.4 Å) and O-H...O across the face x = 12 (D...A 2.9 Å).  `contacts
state` (Show: Hydrogen bonds) must list exactly these three pairs, and the
`hbonds` script command must draw the same three; ecce-contacts --hbonds on
the first two (no cell) must find those two.
Exit status 77 (skip) without Xvfb or binaries.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
STORED = os.path.join(REPO, "data", "client", "examples", "test", "na-geometries",
                      "xtb-na_4_2", "stored", "na_4_2_xtb")
CELL = 12.0
ATOMS = [
    # O-H...O, H...A 2.24 Å: inside 3.5 Å / 30 degrees, beyond the old 2.01 Å
    ("O", 2.00, 2.00, 2.00), ("H", 2.96, 2.00, 2.00), ("H", 1.76, 2.93, 2.00),
    ("O", 5.20, 2.00, 2.00), ("H", 5.79, 2.76, 2.00), ("H", 5.79, 1.24, 2.00),
    # N-H...S, D...A 3.4 Å
    ("N", 2.00, 7.00, 2.00), ("H", 3.01, 7.00, 2.00), ("H", 1.66, 7.48, 2.83),
    ("H", 1.66, 7.48, 1.17),
    ("S", 5.40, 7.00, 2.00), ("H", 5.73, 8.30, 2.00), ("H", 5.73, 7.00, 3.30),
    # O-H...O across the face x = 12: 2.9 Å to the acceptor's image
    ("O", 11.00, 2.00, 7.00), ("H", 11.96, 2.00, 7.00), ("H", 10.76, 2.93, 7.00),
    ("O", 1.90, 2.00, 7.00), ("H", 2.49, 2.76, 7.00), ("H", 2.49, 1.24, 7.00),
]
BONDS = [(1, 2), (1, 3), (4, 5), (4, 6), (7, 8), (7, 9), (7, 10), (11, 12), (11, 13),
         (14, 15), (14, 16), (17, 18), (17, 19)]
# (donor, H, acceptor) labels, as the table and the hbonds command write them
WANT = {("O1", "H2", "O4"), ("N7", "H8", "S11"), ("O14", "H15", "O17")}
WANT_NO_CELL = {(0, 3), (6, 10)}
NO_CELL_ATOMS = 13


def mvm():
    lines = ["title: hbond_rule", "type: molecule", "lattice_vectors: "]
    lines += ["%.10f %.10f %.10f" % tuple(CELL if k == i else 0.0 for k in range(3))
              for i in range(3)]
    lines += ["num_atoms: %d" % len(ATOMS), "atom_info: symbol cart", "atom_list: "]
    lines += ["%s %.10f %.10f %.10f" % a for a in ATOMS]
    lines += ["num_bonds: %d" % len(BONDS), "bond_list: "]
    lines += ["%d %d 1.00000 1" % b for b in BONDS]
    return "\n".join(lines) + "\n"


def calculation(project):
    """The stored Na+ calculation with this structure and no properties."""
    calc = os.path.join(project, "hbond_rule")
    shutil.rmtree(calc, ignore_errors=True)
    shutil.copytree(STORED, calc, symlinks=True)
    for sub in ("Props", "Outputs"):
        for f in os.listdir(os.path.join(calc, sub)):
            os.remove(os.path.join(calc, sub, f))
    open(os.path.join(calc, "Props", ".ecce-meta"), "w").close()
    with open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w") as f:
        f.write(mvm())
    return calc


def table(text):
    """The rows of the last `contacts state`: (centre, hydrogen, partner, kind)."""
    m = list(re.finditer(r"BUILDER: contacts rows=(\d+) .*?\n(.*?)BUILDER: contacts note "
                         r"(.*?)\nBUILDER: contacts end", text, re.S))
    if not m:
        return None, ""
    rows = [l.split("\t") for l in m[-1][2].splitlines() if "\t" in l][1:]
    return rows, m[-1][3]


def cli(build, work):
    path = os.path.join(work, "no-cell.xyz")
    with open(path, "w") as f:
        f.write("%d\nhbond rule, no cell\n" % NO_CELL_ATOMS)
        f.writelines("%s %.5f %.5f %.5f\n" % a for a in ATOMS[:NO_CELL_ATOMS])
    r = subprocess.run([os.path.join(build, "ecce-contacts"), path, "--hbonds",
                        "--format", "json"], capture_output=True, text=True)
    if r.returncode:
        return None, r.stderr
    return {(b["donor"], b["acceptor"]) for b in json.loads(r.stdout)["hbonds"]}, r.stdout


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb", path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    for exe in bo.GUI + ("ecce-contacts",):
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    if not os.path.isdir(os.path.join(STORED, "Parameters")):
        harness.skip("no stored copy %s (tools/examples/preparse.py)" % STORED)
    import xdisplay

    s = harness.Session(build, "hbondrule", {}, local=True, keep=args.keep)
    png = os.path.join(s.state, "png")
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
        got, out = cli(build, s.state)
        check(got == WANT_NO_CELL,
              "ecce-contacts --hbonds, no cell: %s, want %s" % (got, WANT_NO_CELL))
        if got is None:
            say(out[-1500:])
        if not s.services(True):
            check(False, "services came up")
            return 1
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = calculation(project)
        lines = ["wait 5000", "info", "panel Contacts", "wait 1000", "contacts hbonds",
                 "wait 500", "contacts state", "hbonds", "wait 500", "quit"]
        text, _ = bo.runScript(s, display, env, wrappers,
                               ["-context", "file://" + calc + "/"], lines, png,
                               "hbondrule", {})
        check(re.search(r"BUILDER: atoms=%d lattice=yes" % len(ATOMS), text) is not None,
              "the structure and its cell are loaded")
        rows, note = table(text)
        drawn = re.findall(r"BUILDER: hbonds=(\d+)", text)
        pairs = re.findall(r"BUILDER: hbond_pairs(.*)", text)
        if not check(rows is not None and drawn, "a table and a drawing"):
            say(text[-2500:])
            return 1
        listed = {(r[0], r[5], r[1]) for r in rows if r[3] == "hydrogen bond"}
        check(listed == WANT, "the table lists the three bonds: %s" % sorted(listed))
        check(int(drawn[-1]) == len(WANT), "the view draws three: %s" % drawn[-1])
        drew = {tuple(p.split(",")) for p in pairs[-1].split()} if pairs else None
        check(drew == listed, "the view draws the pairs the table lists: %s" % drew)
        across = [r for r in rows if r[0] == "O14"]
        check(len(across) == 1 and abs(float(across[0][2]) - 2.9) < 0.002,
              "D...A across the face: %s" % across)
        first = [r for r in rows if r[0] == "O1"]
        check(len(first) == 1 and abs(float(first[0][2]) - 3.2) < 0.002 and
              abs(float(first[0][6]) - 2.24) < 0.002,
              "Distance is D...A (3.2), H...A (2.24) its own column: %s" % first)
        check("not listed" not in note or "Coordination" in note, "note: " + note)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
