#!/usr/bin/env python3
"""A docking series from a Vina template (#1373).

Local data, no data server and nothing launched.  A docking set-up is made
from a complex (`launchjob docksetup`, the Organizer's Create without the
dialog), and `ecce-batch-smiles --template` on that calculation must make one
Vina calculation per row of a table, each the template's receptor with the
row's molecule as its ligand, all docked in the one box the template carries:
affinities from different boxes do not compare, so the box is the thing the
series must not recompute.

Three templates, since what the box is decides what may be made:

  placed    the box the Builder's Docking Box Around Selection wrote: every
            member carries exactly it, and its ligand starts at its centre.
  automatic a placed structure with the box left automatic (centred on the
            calculation's own ligand): the box is worked out once, by
            ai.vina's rule, and frozen on every member -- a member with an
            automatic box of its own would be scored in a different box.
  unplaced  the box docking set-up leaves behind, following the ligand it
            parked clear of the receptor: it is not on a binding site, so
            every row is refused with that reason and nothing is made.

    tests/launch/dock_series_test.py [--build build-cmake] [--keep]

ECCE_BATCH_GDB=1 runs ecce-batch-smiles under gdb and prints its output, for a
backtrace when it dies rather than an exit status.

Exit status 77 (CTest SKIP) without the built binaries.
"""

import argparse
import json
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402

PROJECT_META = os.path.join(REPO, "tools", "screenshots", "data", "project.ecce-meta")
COMPLEX = os.path.join(REPO, "tests", "dock", "fixtures", "1hvr-complex.pdb")

#  Small fragments, so the SMILES clean-up is quick; the last is an anion, to
#  show the member carries its own charge and not the template's.
ROWS = [
    ("phenol", "Oc1ccccc1", "4.1", 0),
    ("aniline", "Nc1ccccc1", "2.0", 0),
    ("benzoate", "c1ccccc1C(=O)[O-]", "0.7", -1),
]
BAD = ("broken", "C1CC(", "1.0")

#  The box the "placed" template gets: a round one, so a member that recomputed
#  anything at all would differ.
PLACED = {"X": (12.0, 22.0), "Y": (-3.5, 20.0), "Z": (7.5, 24.0)}

failures = []


def check(ok, what, detail=""):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            say("      | %s" % str(detail)[:400])
    return ok


def calcDir(url):
    path = url.rstrip("/")
    return path[len("file://"):] if path.startswith("file://") else path


def project(s, name):
    path = os.path.join(calcDir(s.userUrl()), name)
    os.makedirs(path)
    shutil.copy(PROJECT_META, os.path.join(path, ".ecce-meta"))
    return "file://" + path


def structureOf(text):
    """{keyword: rows of words below it} of chemsys.mvm text."""
    rows, key = {}, None
    for line in text.splitlines():
        m = re.match(r"\s*([a-z_]+):\s*(.*)$", line)
        if m:
            key = m.group(1)
            rows[key] = []
        elif key and line.strip():
            rows[key].append(line.split())
    return rows


def atoms(s, url):
    """[(element, x, y, z)] of a calculation's structure."""
    rc, text = s.driver("structure", url)
    if rc != 0:
        return []
    out = []
    for w in structureOf(text).get("atom_list", []):
        if len(w) >= 4:
            out.append((w[0], float(w[1]), float(w[2]), float(w[3])))
    return out


def residueNames(s, url):
    """Residue name of every atom, from the stored structure's pdb_list block.

    Fixed columns, as Fragment::dumpMVM writes them and its reader takes them
    back: coupling at 0, atom name at 2, residue name at 7.  A blank name is a
    real answer here, so the line cannot be split on whitespace.
    """
    rc, text = s.driver("structure", url)
    if rc != 0:
        return []
    out, inside = [], False
    for line in text.splitlines():
        m = re.match(r"\s*([a-z_]+):", line)
        if m:
            inside = m.group(1) == "pdb_list"
            continue
        if inside and line.strip():
            out.append(line[7:11].strip())
    return out


def gui(s, url, *keys):
    rc, text = s.driver("guiget", url, *keys)
    got = {}
    for line in text.splitlines():
        if "=" in line and not line.startswith(" "):
            k, v = line.split("=", 1)
            got[k] = v
    return got if rc == 0 else {}


def spec(text):
    """The atom numbers ES.Runtype.Docking.LigandAtoms names (1-based)."""
    out = []
    for part in text.replace(" ", "").split(","):
        if not part:
            continue
        if "-" in part[1:]:
            a, b = part.split("-", 1)
            out += list(range(int(a), int(b) + 1))
        else:
            out.append(int(part))
    return out


def box(values):
    return tuple(float(values.get("ES.Runtype.Vina.Box%s%s" % (what, axis), "nan"))
                 for what in ("Center", "Size") for axis in "XYZ")


def same(a, b):
    return len(a) == len(b) and all(
        x == y or (isinstance(x, float) and isinstance(y, float) and abs(x - y) < 1e-6)
        for x, y in zip(a, b))


def runBatch(s, folder, table, template, expect):
    """ecce-batch-smiles --template on the table; returns its JSON rows."""
    argv = [os.path.join(s.home, "bin", "ecce-batch-smiles"), "--json",
            "--template", template, "--response", "IC50 (uM)", folder, table]
    #  ECCE_BATCH_GDB=1 runs it under gdb, for a backtrace when it dies.
    if os.environ.get("ECCE_BATCH_GDB"):
        argv = ["gdb", "--batch", "-ex", "run", "-ex", "bt", "--args"] + argv
    rc, out = s.run(argv, timeout=900)
    if os.environ.get("ECCE_BATCH_GDB"):
        say(out)
    js = [l for l in out.splitlines() if l.startswith("{")]
    data = json.loads(js[-1]) if js else {}
    say("  rc=%s made=%s failed=%s" % (rc, data.get("made"), data.get("failed")))
    check(data.get("made") == expect,
          "%d of the %d rows made" % (expect, len(ROWS) + 1), out[-800:])
    return data.get("rows", [])


def checkMember(s, row, template, templateAtoms, wantBox, ligandAtoms):
    """One member: the template's receptor, its box, the row's own ligand."""
    name = row["name"]
    got = atoms(s, row["url"])
    receptor = len(templateAtoms) - len(ligandAtoms)
    check(len(got) > receptor, "%s: receptor and ligand" % name, len(got))
    #  The receptor comes first and is untouched: the same atoms, where they were.
    kept = [a for i, a in enumerate(templateAtoms) if i + 1 not in ligandAtoms]
    check(same(got[:receptor], kept), "%s: the template's receptor, atom for atom" % name,
          (got[:receptor][:2], kept[:2]))

    #  A ligand built from SMILES carries no residue; without one of its own it is
    #  nameless in the pose contacts, and deleting one of its atoms asserts in a
    #  fragment that has residues at all (Andy, 12-25).
    res = residueNames(s, row["url"])
    if check(len(res) == len(got), "%s: a residue for every atom" % name,
             (len(res), len(got))):
        check(set(res[receptor:]) == {"LIG"}, "%s: the ligand's residue is LIG" % name,
              sorted(set(res[receptor:])))
        check("LIG" not in set(res[:receptor]),
              "%s: the receptor's own residues are untouched" % name,
              sorted(set(res[:receptor]))[:4])

    values = gui(s, row["url"])
    check(box(values) == wantBox, "%s: the template's search box" % name,
          (box(values), wantBox))
    check(values.get("ES.Runtype.Vina.BoxAuto") == "0" and
          values.get("ES.Runtype.Vina.BoxUnplaced") == "0",
          "%s: the box is placed, not automatic" % name, values.get("ES.Runtype.Vina.BoxAuto"))
    mine = spec(values.get("ES.Runtype.Docking.LigandAtoms", ""))
    check(mine == list(range(receptor + 1, len(got) + 1)),
          "%s: the ligand is this row's atoms" % name, mine[:4])
    charge = [r[3] for r in ROWS if r[0] == name]
    check(values.get("ES.Runtype.Docking.LigandCharge") == str(charge[0]),
          "%s: the ligand's own charge (%d)" % (name, charge[0]),
          values.get("ES.Runtype.Docking.LigandCharge"))
    #  Vina searches the box wherever the ligand starts, but a member drawn off
    #  the site reads as a mistake: it starts at the centre of its box.
    ligand = got[receptor:]
    mid = [sum(a[k + 1] for a in ligand) / len(ligand) for k in range(3)]
    check(all(abs(mid[k] - wantBox[k]) < 1e-3 for k in range(3)),
          "%s: the ligand starts at the box centre" % name, (mid, wantBox[:3]))
    #  The deck is what Vina is actually run with, and ai.vina wrote it from the
    #  stored settings: it is the independent check that the member was not left
    #  with the template's deck (its ligand, its box).
    deck = os.path.join(calcDir(row["url"]), "Inputs", "vina.vinain")
    text = open(deck, errors="replace").read() if os.path.exists(deck) else ""
    if check(bool(text), "%s: a deck was written" % name, deck):
        got = []
        for key in ("center_x", "center_y", "center_z", "size_x", "size_y", "size_z"):
            m = re.search(r"^%s\s*=\s*(\S+)" % key, text, re.M)
            got.append(float(m.group(1)) if m else float("nan"))
        check(same(got, list(wantBox)), "%s: the deck's box is the template's" % name,
              (got, wantBox))
    #  Everything else of the set-up is the template's.
    rest = gui(s, template)
    for key in ("ES.Theory.Vina.Exhaustiveness", "ES.Theory.Vina.Scoring",
                "ES.Theory.Vina.NumModes"):
        if key in rest:
            check(values.get(key) == rest[key], "%s: %s kept" % (name, key.rsplit(".", 1)[-1]),
                  (values.get(key), rest[key]))


def frozenBox(templateAtoms, ligandAtoms, margin=5.0):
    """ai.vina's search_box for the template's ligand: the bounding box plus the
    margin on each side, never under 16 A, to a tenth of an Angstrom."""
    lig = [a for i, a in enumerate(templateAtoms) if i + 1 in ligandAtoms]
    lo = [min(a[k + 1] for a in lig) for k in range(3)]
    hi = [max(a[k + 1] for a in lig) for k in range(3)]
    centre = [float("%.1f" % ((lo[k] + hi[k]) / 2.0)) for k in range(3)]
    size = [max(16.0, float("%.1f" % (hi[k] - lo[k] + 2 * margin))) for k in range(3)]
    return tuple(centre + size)


def setup(s, folder, name):
    """Docking set-up's Create: the complex split, stored and made a calculation."""
    rc, out = s.driver("docksetup", folder, name, COMPLEX, "setup", timeout=600)
    if not check(rc == 0, "docking set-up made %s" % name, out[-600:]):
        return None, []
    lines = out.strip().splitlines()
    url = [l for l in lines if l.startswith("file://")][-1]
    ligand = [l for l in lines if l.startswith("ligand: ")][-1][len("ligand: "):]
    return url, spec(ligand)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    harness.prerequisites(build, ())
    for exe in ("ecce-batch-smiles", "launchjob"):
        if not os.path.exists(harness.buildtree.exe(os.path.join(build, exe))):
            harness.buildtree.missing("%s is not built" % exe)
    s = harness.Session(build, "dockseries", {}, local=True, keep=args.keep)
    work = os.path.join(s.state, "tables")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    table = os.path.join(work, "ligands.csv")
    with open(table, "w") as h:
        h.write("name,SMILES,IC50 (uM)\n")
        for r in ROWS:
            h.write("%s,%s,%s\n" % (r[0], r[1], r[2]))
        h.write(",".join(BAD) + "\n")
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1

        say("--- the template: a docking set-up whose box was never placed")
        folder = project(s, "series-unplaced")
        template, ligand = setup(s, folder, "docking")
        if template is None:
            return 1
        values = gui(s, template)
        check(values.get("ES.Runtype.Vina.BoxUnplaced") == "1",
              "set-up marks the box unplaced", values)
        rows = runBatch(s, folder, table, template, 0)
        why = [r.get("note", "") for r in rows if r["name"] == "phenol"]
        check(why and "has not been placed" in why[0],
              "every row is refused, with the reason", why)
        check(not os.path.exists(os.path.join(calcDir(folder), "phenol")),
              "nothing was made")

        say("--- the template: the box placed on the site")
        folder = project(s, "series-placed")
        template, ligand = setup(s, folder, "docking")
        if template is None:
            return 1
        before = atoms(s, template)
        say("  the template: %d atoms, %d of them its ligand" % (len(before), len(ligand)))
        put = ["ES.Runtype.Vina.BoxAuto=0", "ES.Runtype.Vina.BoxUnplaced=0"]
        for axis, (centre, size) in PLACED.items():
            put.append("ES.Runtype.Vina.BoxCenter%s=%.1f" % (axis, centre))
            put.append("ES.Runtype.Vina.BoxSize%s=%.1f" % (axis, size))
        rc, out = s.driver("guiset", template, *put)
        if not check(rc == 0, "the box was placed on the template", out[-400:]):
            return 1
        want = tuple([PLACED[a][0] for a in "XYZ"] + [PLACED[a][1] for a in "XYZ"])
        rows = runBatch(s, folder, table, template, len(ROWS))
        made = [r for r in rows if r["made"]]
        check(sorted(r["name"] for r in made) == sorted(r[0] for r in ROWS),
              "one calculation per good row", [r["name"] for r in made])
        bad = [r for r in rows if not r["made"]]
        check(len(bad) == 1 and bad[0]["name"] == "broken" and bad[0]["note"],
              "the unreadable row drops out with its reason", bad)
        for row in made:
            checkMember(s, row, template, before, want, ligand)
        check(atoms(s, template) == before, "the template itself is unchanged")

        say("--- the template: a placed structure with an automatic box")
        folder = project(s, "series-auto")
        template, ligand = setup(s, folder, "docking")
        if template is None:
            return 1
        rc, out = s.driver("guiset", template, "ES.Runtype.Vina.BoxAuto=1",
                           "ES.Runtype.Vina.BoxUnplaced=0")
        check(rc == 0, "the template keeps the automatic box", out[-400:])
        before = atoms(s, template)
        want = frozenBox(before, ligand)
        say("  ai.vina's box for the template's ligand: %s" % (want,))
        rows = runBatch(s, folder, table, template, len(ROWS))
        made = [r for r in rows if r["made"]]
        for row in made:
            checkMember(s, row, template, before, want, ligand)
        boxes = {box(gui(s, r["url"])) for r in made}
        check(len(made) == len(ROWS) and len(boxes) == 1,
              "the series shares one box", boxes)
        check(made and all("automatic" in r.get("note", "") for r in made),
              "each note says the box came from the template's ligand",
              [r.get("note") for r in made][:1])
    finally:
        left = s.stop()
        if left:
            failures.append("processes left running: %r" % left)
    say("")
    if failures:
        say("FAILED (%d): %s" % (len(failures), "; ".join(failures)))
        return 1
    say("PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
