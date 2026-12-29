#!/usr/bin/env python3
"""Spin per atom at a glance (#616): the MOs panel's Spin Density view, headless.

    ECCE_TEST_HOME=... ECCE_TEST_WRAPPERS=... tests/apps/spin_panel_test.py

Opens the O2 triplet (ROKS) and checks the summary line names the atom with
the largest |spin|, the per-element table adds up to 2S, and that "Show on
structure" recolours the atoms and putting it off restores the colours.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
import xdisplay   # noqa: E402
import ecceqm_motable_test as mt   # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402


def colourBlocks(log, name):
    blocks, cur = {}, None
    for line in log.splitlines():
        m = re.match(r"PLOTSHOT-SPINCOLOURS %s (\w+)" % re.escape(name), line)
        if m:
            cur = blocks.setdefault(m.group(1), [])
        elif line.startswith("PLOTSHOT-SPINCOLOUR ") and cur is not None:
            cur.append(line.split(" ", 1)[1])
    return blocks


def checkOverlaps(display, results):
    """#1598: the manual walk's route to the spin density view (MOs panel
    first, then the Spin Density field, then Compute) in the default panel
    mode of a 1100 x 822 Viewer on a 1600 x 1000 screen: the Isovalue row,
    View Coefficients and the field note were drawn on the spin tables.
    Measured on a screen of its own, as large as the walk's, so the frame
    is not held to the 768 px of the other checks."""
    folder = os.path.join(fixture.stateDir(), "spin-ch3-localdata")
    urls = installLocal(folder, {"ch3": os.path.join(
        mt.REPO, "tests", "ecceqm", "fixtures", "ch3-uks")})
    os.environ["ECCE_LOCAL_DATA"] = folder
    restore = fixture.settleUpgradeNotices()
    try:
        script = os.path.join(folder, "script")
        #  787 = the walk's 822 px window less its tab row.  The second size
        #  is a shorter pane still, for a pane of the same kind.
        with open(script, "w") as h:
            h.write("wait 8000\nframesize 1100 787\nwait 1500\n"
                    "background 1 1 1\ncoords\n"
                    "panel MOs\nwait 5000\n"
                    "mofield Spin Density\nwait 1500\npaneloverlaps\n"
                    "mopanel compute\nwait 5000\npaneloverlaps\n"
                    "framesize 1100 720\nwait 2500\npaneloverlaps\nquit\n")
        env = {"ECCE_BUILDER_SCRIPT": script}
        with xdisplay.Display(screen="1600x1000x24") as big:
            log = apps.run(big, "builder", args=("-context", urls["ch3"]),
                           windowTimeout=120, settle=300, env=env).log or ""
        failed = [l for l in log.splitlines()
                  if l.startswith("ECCE_BUILDER_SCRIPT:") and ": FAIL" in l]
        if failed:
            results.fail("overlap", "script steps failed: %r" % failed)
        counts = re.findall(r"BUILDER: paneloverlaps (\d+) pane (\d+x\d+) content (\d+) in (.*)", log)
        overlaps = re.findall(r"BUILDER: overlap (.*)", log)
        drawn = re.findall(r"BUILDER: drawn (.*)", log)
        mos = counts
        if len(mos) != 3:
            results.fail("overlap", "paneloverlaps ran %d times, not 3: %r" % (len(mos), counts))
        elif any(c[0] != "0" for c in mos):
            results.fail("overlap", "controls drawn over each other (%r): %r; %r" % (
                mos, overlaps, drawn))
        print("  overlap: %r" % (counts,))
        for line in drawn:
            print("  drawn: " + line)
    finally:
        restore()
        os.environ.pop("ECCE_LOCAL_DATA", None)


def checkApp(display, name, results, verbose=False):
    checkOverlaps(display, results)
    folder = os.path.join(fixture.stateDir(), "spin-localdata")
    urls = installLocal(folder, {"o2": mt.CALCS["o2"]})
    os.environ["ECCE_LOCAL_DATA"] = folder
    restore = fixture.settleUpgradeNotices()
    try:
        scene = os.path.join(folder, "scene")
        out = os.path.join(folder, "shots")
        os.makedirs(out, exist_ok=True)
        with open(scene, "w") as h:
            h.write("ptree categories\n"
                    "list Surfaces\nhold 1\nmotable density-note\n"
                    "mofield Spin Density\nhold 1\nmotable spin-note\n"
                    "mofield ELF\nhold 1\nmotable elf-note\n"
                    "mofield LOL\nhold 1\nmotable lol-note\n"
                    "mofield NCI\nhold 1\nmotable nci-note\n"
                    "list MOs\nhold 1\nmotable mos-note\n"
                    "property Surfaces\nhold 1\nmofield ESP on Density\nhold 1\nmotable esp-note\n"
                    "ptree selected-surface\n"
                    "list Surfaces\nmofield Spin Density\nhold 1\n"
                    "plotshot spinv 0 0 MOs:dockedspin\n"
                    "plotshot spinc 0 0 MOs:dockedspinpaint\nhold 1\n")
        log = apps.run(display, "builder", args=("-context", urls["o2"]),
                       windowTimeout=120, settle=300,
                       env={"ECCE_PANEL_MODE": "detail", "ECCE_PANEL_FULLSCREEN": "1", "ECCE_VIEWER_SCENE": scene,
                            "ECCE_VIEWER_SCENE_OUT": out}).log or ""
        categories_path = os.path.join(out, "categories.txt")
        categories = open(categories_path).read().splitlines() if os.path.exists(categories_path) else []
        if [l for l in categories if l.startswith("entry Surfaces/")]:
            results.fail("surfaces", "Surfaces is still a category")
        if "entry Orbitals/Surfaces" not in categories:
            results.fail("surfaces", "no Surfaces entry under Orbitals: %r" % categories)
        for moved in ("Density", "Spin Density", "ESP on Density", "ELF", "LOL", "NCI"):
            if any(l.endswith("/" + moved) for l in categories):
                results.fail("surfaces", moved + " is listed as an entry of its own")
        for unchanged in ("Density Map", "Density Profile"):
            if "entry Orbitals/" + unchanged not in categories:
                results.fail("surfaces", unchanged + " moved or renamed")
        expected_notes = {
            "density-note": ("Density", "Total electron density ρ(r). The surface encloses the region where ρ exceeds the isovalue (au)."),
            "spin-note": ("Spin Density", "ρ_α - ρ_β: where the unpaired electrons are; the two colours mark alpha and beta excess."),
            "esp-note": ("ESP on Density", "Electrostatic potential on a density surface: red negative (electron-rich), blue positive."),
            "elf-note": ("ELF", "Electron localisation function, 0 to 1; values near 1 mark localised pairs: bonds, lone pairs, core shells."),
            "lol-note": ("LOL", "Localised orbital locator, 0 to 1; as ELF, with sharper separation between basins."),
            "nci-note": ("NCI", "Reduced density gradient at low density, coloured by sign(λ2)ρ: blue hydrogen bonds and other attraction, green weak contacts with little density overlap, red steric repulsion."),
        }
        for state, (label, description) in expected_notes.items():
            path = os.path.join(out, state + ".txt")
            lines = open(path).read().splitlines() if os.path.exists(path) else []
            for expected in ("fieldSelected " + label, "fieldNote " + description,
                             "fieldNoteShown 1", "fieldTypeTip " + description):
                if expected not in lines:
                    results.fail("surfaces", state + " missing " + expected)
        def state(name):
            path = os.path.join(out, name + ".txt")
            return open(path).read().splitlines() if os.path.exists(path) else []
        density = state("density-note")
        types = [l for l in density if l.startswith("fieldTypes ")]
        if not types or not types[0].startswith(
                "fieldTypes Density | Spin Density | ESP on Density | ELF | LOL | NCI"):
            results.fail("surfaces", "Surfaces drop-down wrong: %r" % types)
        if any(" MO" in l for l in types):
            results.fail("surfaces", "orbital choice in the Surfaces drop-down: %r" % types)
        for name in ("density-note", "nci-note", "esp-note"):
            lines = state(name)
            for expected in ("surfaceMode 1", "tableShown 0", "coefControlsShown 0"):
                if expected not in lines:
                    results.fail("surfaces", name + " (no orbital table or coefficient controls) missing " + expected)
        mos = state("mos-note")
        for expected in ("surfaceMode 0", "tableShown 1", "coefControlsShown 1", "fieldTypes MO"):
            if expected not in mos and not any(l.startswith(expected + " ") or l == expected for l in mos):
                results.fail("surfaces", "MOs panel missing " + expected)
        if any(l.startswith("fieldTypes") and "Density" in l for l in mos):
            results.fail("surfaces", "MOs drop-down still lists surfaces")
        selected_path = os.path.join(out, "selected-surface.txt")
        selected = open(selected_path).read() if os.path.exists(selected_path) else ""
        if "tree Surfaces\n" not in selected or "shown MOs\n" not in selected:
            results.fail("surfaces", "menu did not select the existing MOs pane: " + selected)
        text = mt.parseState(log, "spinv").get("spinView", "")
        m = re.search(r"largest spin: (O\d) (-?\d+\.\d+) \(Mulliken\)", text)
        if not m or abs(abs(float(m.group(2))) - 1.0) > 0.1:
            results.fail("spin", "largest-spin line wrong: %r" % text)
        lines = text.split("\\n")
        i = [k for k, l in enumerate(lines) if l.startswith("Element | ")]
        sums = {}
        for l in lines[i[0] + 1:] if i else []:
            c = l.split(" | ")
            if len(c) == 2:
                sums[c[0].strip()] = float(c[1])
        if set(sums) != {"O"} or abs(sums["O"] - 2.0) > 0.05:
            results.fail("spin", "element sums should be O 2.0 (2S): %r" % sums)
        b = colourBlocks(log, "spinc")
        if set(b) != {"before", "on", "off"}:
            results.fail("spin", "no colour blocks: %r" % list(b))
        else:
            if not b["on"] or b["on"] == b["before"]:
                results.fail("spin", "Show on structure left the colours unchanged")
            if b["off"] != b["before"]:
                results.fail("spin", "off did not restore: %r vs %r" % (b["off"], b["before"]))
            if not all(l.startswith("1 ") for l in b["on"]):
                results.fail("spin", "atoms not coloured per atom while on: %r" % b["on"])
        print("  spin: %s, sums %r, colour blocks %s" % (
            m.group(0) if m else None, sums, {k: len(v) for k, v in b.items()}))
    finally:
        restore()
        os.environ.pop("ECCE_LOCAL_DATA", None)


if __name__ == "__main__":
    xdisplay.SCREEN = mt.SCREEN
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    sys.exit(run_tests.main())
