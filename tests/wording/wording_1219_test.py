#!/usr/bin/env python3
"""#1219: the shipped wording names units by their symbols and says what a
menu item does.  Usage: wording_1219_test.py <source dir>"""
import pathlib
import re
import sys

src = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")
failures = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failures.append(what)


def text(rel):
    return (src / rel).read_text(encoding="utf-8")


# Preferences > Units shows each family's FullName.
for fam in sorted((src / "data/client/config").glob("*.family")):
    full = re.search(r"^FullName:\s*(.*)$", fam.read_text(encoding="utf-8"), re.M).group(1)
    check(not re.search(r"kJoule|Mole|Angstrom|Hartree:|Radian|Degree", full),
          f"{fam.name} FullName in symbols: {full!r}")
check("FromUTF8" in text("src/wxgui/wxdialogs/GlobalPrefs.C").split("getFullFamilyNames")[1][:300],
      "Preferences reads the family names as UTF-8 (Å)")

# Unit labels next to fields: drawn through unitLabel when made and when the
# family changes.
check("unitLabel(" in text("src/wxgui/ewxClasses/ewxUnitHelper.C"),
      "a unit field's label is drawn with unitLabel")
check(re.search(r"label->SetLabel\([^;]*unitLabel\(to\)", text("src/wxgui/ewxClasses/ewxWindowUtils.C")),
      "a family change redraws the unit label with unitLabel")
check("kJoule" not in text("src/apps/mdprepare/MDPrepGUI.C"),
      "MD Prepare's PMF unit labels name kJ/mol")

# Organizer > Options.
old = "Invoke Default Tool at Creation"
new = "Open New Calculations in the Editor"
for rel in ("src/apps/organizer/CalcMgrGUI.C", "help/src/organizer-menubar.md",
            "help/src/calculation-steps.md"):
    check(old not in re.sub(r"\s+", " ", text(rel)), f"{rel}: no '{old}'")
check(new in text("src/apps/organizer/CalcMgrGUI.C"), f"Options menu has '{new}'")
check(new in text("help/src/organizer-menubar.md"), f"help names '{new}'")

sys.exit(1 if failures else 0)
