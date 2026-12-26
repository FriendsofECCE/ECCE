#!/usr/bin/env python3
"""Compare With... of the Hirshfeld Charges panel on two stored cells of sodium chloride (#704).

    tests/apps/charge_difference_panel_test.py [--build build-cmake] [--png DIR]

The open calculation has one sodium ion more than the one it is compared with, and another
origin.  The list, the colours of the atoms, Show Values, a second calculation, one with other
axes, Show in viewer off and the closed panel are checked; the dialog that chooses the
calculation is not opened.  Exit status 77 (skip) without Xvfb or binaries."""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(REPO, "tests", "launch")]

import periodic_window as pw  # noqa: E402
from builder_overlay_test import check  # noqa: E402

STORED = "packing-in-solids/qe-nacl/stored/nacl"
PANEL = "Hirshfeld Charges"
EMPTY = [0.18] * 4 + [-0.18] * 4
#  Na 2 gains, every Cl loses the same, the other Na are as before; the last is the new ion.
FILLED = [0.18, 0.21, 0.18, 0.18] + [-0.24] * 4 + [0.35]
OTHER = [0.18] * 4 + [-0.30] * 4       # Cl changes the other way


def structure(calc, shift=0.0, scale=1.0, extra=False):
    path = os.path.join(calc, "Parameters", "chemsys.mvm")
    lines = open(path).read().splitlines()
    at = lines.index("atom_list: ")
    cell = lines.index("lattice_vectors: ")
    lines[cell + 1] = "%.10f 0.0 0.0" % (5.640024 * scale)
    for i in range(at + 1, at + 9):
        name, *xyz = lines[i].split()
        x, y, z = map(float, xyz)
        lines[i] = "%s %.10f %.10f %.10f" % (name, x * scale + shift, y, z)
    if extra:
        lines[at - 2] = "num_atoms: 9"
        types = lines.index("atom_type_list:")
        lines.insert(types + 1, lines[types + 1])
        lines.insert(types, lines[types - 1])
        lines.insert(at + 9, "Na %.10f 1.4100060000 1.4100060000" % (1.410006 + shift))
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")


def main():
    with pw.window("chargediff", __doc__) as w:
        for name, charges, how in (("empty", EMPTY, {}), ("filled", FILLED, {"shift": 0.4, "extra": True}),
                                   ("other", OTHER, {}), ("stretched", EMPTY, {"scale": 1.3})):
            calc = w.copy(STORED, name)
            structure(calc, **how)
            pw.store(calc, "HIRSHFELD", pw.vector("HIRSHFELD", "e", charges))
        url = {n: "file://%s/" % os.path.join(w.project, n) for n in ("empty", "filled", "other", "stretched")}
        diff = "chargediff %s " + PANEL
        text, shots = w.run(os.path.join(w.project, "filled"), [
            "hold 1", "atomcolours normal", "panel " + PANEL, "hold 1", "atomcolours charges", "shot charges",
            diff % url["empty"], "atomcolours change", "shot change",
            "chargevalues " + PANEL, "atomcolours again", "shot again",
            diff % url["other"], "atomcolours second", "shot second",
            diff % url["stretched"], "atomcolours refused", "shot refused",
            "viewer " + PANEL, "hold 1", "atomcolours unticked", "shot unticked",
            diff % url["empty"], "atomcolours ticked",
            "paneclose " + PANEL.replace(" ", "_"), "hold 1", "atomcolours closed", "shot closed"], "chargediff", scene=True)
        wrong = [l for l in text.splitlines() if l.startswith("ECCE_VIEWER_SCENE:")]
        check(not wrong, "every line of the script ran: %s" % "; ".join(wrong))
        colours = {m[1]: (m[2], m[3].split()) for m in re.finditer(r"^ATOMCOLOURS (\S+) (\S+) ?(.*)$", text, re.M)}
        seen = lambda name: colours.get(name, ("-", []))
        said = re.findall(r"^CHARGEDIFF (ok|refused)\n(.*?)CHARGEDIFF-END", text, re.M | re.S)
        check([s[0] for s in said] == ["ok", "ok", "refused", "ok"], "three comparisons and one refusal: %s" % [s[0] for s in said])
        said += [("", "")] * (4 - len(said))

        first = said[0][1]
        pairs = re.findall(r"^\S+ +(Na|Cl)(\d) +(\S+) +(\S+) +(\S+) +(\S+)$", first, re.M)
        #  Equivalent sodium atoms can be exchanged, so by element and size.
        want = sorted((e, round(q - p, 4)) for e, p, q in zip(["Na"] * 4 + ["Cl"] * 4, EMPTY, FILLED))
        check(sorted((p[0], float(p[4])) for p in pairs) == want,
              "the list has the change of each of the eight atoms")
        check(pairs and max(float(p[5]) for p in pairs) < 0.01, "the other origin is not taken for a movement")
        check("Only in B" in first and re.search(r"Na9 +\+0\.3500", first), "the new ion is listed apart")
        check(re.search(r"Cl +4 atoms +-0\.2400", first), "the sum of the chlorine atoms is listed")

        kind, own = seen("change")
        check(kind == "own" and len(own) == 9, "each atom has its own colour")
        if len(own) == 9:
            check(own[8] == "0.450,0.450,0.450", "the new ion is grey (%s)" % own[8])
            check(own[0] == own[2] == own[3] and len(set(own[4:8])) == 1, "equal changes have one colour")
            check(len({own[0], own[1], own[4], own[8]}) == 4, "gain, loss, no change and no partner differ")
        check(seen("charges")[0] == "own" and seen("again") == seen("charges"), "Show Values: the colours of the charges again")
        check(own != seen("charges")[1], "the change is not coloured as the charges")
        second = seen("second")[1]
        check("other" in said[1][1].split("\n")[0] and re.search(r"Cl +4 atoms +\+0\.2400", said[1][1]),
              "the second calculation has its own list")
        check(len(second) == 9 and len(own) == 9 and second[4] != own[4] and second[0] == second[2], "and its own colours")
        check(seen("refused") == seen("charges") and "Na1" not in said[2][1] and len(said[2][1]) > 40,
              "other axes: the reason instead of a list, the colours of the charges: %s" % said[2][1].strip().split("\n")[-1])
        normal = seen("normal")
        check(normal[0] == "element" and seen("unticked") == normal, "Show in viewer off: the colours of the elements")
        check(seen("ticked") == seen("change"), "comparing takes the viewer again")
        check(seen("closed") == normal, "panel closed: the colours of the elements")
        check(len(shots) == 7, "photographed: %s" % " ".join(sorted(shots)))
    return pw.result()


if __name__ == "__main__":
    sys.exit(main())
