#!/usr/bin/env python3
"""The list of curves in the Band Structure panel on a silicon calculation of ECCE-PW (#704).

    tests/apps/band_split_panel_test.py [--build build-cmake] [--png DIR]

The stored example gets the density of states with sites and shells that ECCE-PW wrote in
tests/pw/ecce_golden/si-dos-sites.epwout.  Elements, "s, p, d" and the site labels are chosen
one after the other; the exported columns must be the sums of the stored ones, and the picture
must have a different set of colours each time.  Exit status 77 (skip) without Xvfb or binaries."""

import contextlib
import io
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(REPO, "tests", "launch"), os.path.join(REPO, "tests", "pw")]

import ecce_results_test as results  # noqa: E402
import periodic_window as pw  # noqa: E402
from builder_overlay_test import check  # noqa: E402

LABELS = ["Si/Si1/s", "Si/Si1/p", "Si/Si2/s", "Si/Si2/p"]
SHELL = {"s": "#0072B2", "p": "#D55E00"}


def rows(found, key, width):
    v = [float(x) for x in found[key][-1][0]]
    return [v[i:i + width] for i in range(0, len(v), width)]


def pixels(picture, colour):
    out = subprocess.run(["convert", picture, "-fill", "black", "+opaque", colour, "-fill", "white", "-opaque", colour,
                          "-format", "%[fx:mean*w*h]", "info:"], capture_output=True, text=True).stdout
    return float(out or 0)


def main():
    with contextlib.redirect_stdout(io.StringIO()):
        found = results.properties(os.path.join(REPO, "tests", "pw", "ecce_golden", "si-dos-sites.epwout"))
    parts = rows(found, "DOSELEMENT", 5)
    with pw.window("bandsplit", __doc__) as w:
        calc = w.copy("metals-semiconductors-insulators/eccepw-silicon_bands/stored/silicon_bands", "silicon")
        pw.store(calc, "DOS", pw.table("DOS", "eV", ["Energy", "Density", "Integral"], rows(found, "DOS", 3)))
        pw.store(calc, "DOSELEMENT", pw.table("DOSELEMENT", "eV", ["Energy"] + LABELS, parts))
        cases = [("elements", "Elements", {"Si": (1, 2, 3, 4)}),
                 ("shells", "s, p, d", {"s": (1, 3), "p": (2, 4)}),
                 ("sites", "Si: site labels", {"Si1": (1, 2), "Si2": (3, 4)})]
        lines = ["wait 5000", "bandsplit"]
        for name, words, _ in cases:
            lines += ["bandsplit " + words, "wait 300", "shot " + name,
                      "bandcsv %s" % os.path.join(w.session.state, name + ".csv"),
                      "bandpng %s" % os.path.join(w.png, "bandsplit-%s-export.png" % name)]
        text, shots = w.run(calc, lines + ["bandsplit Mg: site labels", "quit"], "bandsplit",
                            {"ECCE_OPEN_PANEL": "Band Structure"})
        said = re.findall(r"bandsplit (ok|failed) curves=(\d+) list=(.*?) \| (.*)", text)
        check(len(said) == 5 and all(x[2] == "Elements|s, p, d|Si: site labels" for x in said),
              "the list has the elements, the shells and the sites, each once: %s" % (said[0][2:3] if said else "-"))
        check([x[:2] for x in said] == [("ok", "1"), ("ok", "1"), ("ok", "2"), ("ok", "2"), ("failed", "2")],
              "each choice gives its curves; an unknown name changes nothing")
        for (name, words, columns), line in zip(cases, said[1:]):
            check("shares of " + ", ".join(columns) + "." in line[3], "%s: the panel names %s" % (words, ", ".join(columns)))
            path = os.path.join(w.session.state, name + "-dos.csv")
            table = [l.split(",") for l in open(path) if l[0] != "#"] if os.path.exists(path) else [[]]
            heads = [h.strip() for h in table[0]]
            good = len(table) == len(parts) + 1 and [h for h in heads if h in (c + " per eV" for c in columns)] == [c + " per eV" for c in columns]
            check(good, "%s: the CSV has their columns (%s)" % (words, heads))
            if good:
                check(all(abs(float(r[heads.index(c + " per eV")]) - sum(p[i] for i in which)) < 1e-5
                          for r, p in zip(table[1:], parts) for c, which in columns.items()),
                      "%s: every row is the sum of the stored columns" % words)
            picture = os.path.join(w.png, "bandsplit-%s-export.png" % name)
            seen = {s: pixels(picture, colour) for s, colour in SHELL.items()} if os.path.exists(picture) else {}
            check(bool(seen) and all((n > 100) == (name == "shells") for n in seen.values()),
                  "%s: the colours of s and p are in the picture only for the shells (%s)" % (words, seen))
            check(name in shots, "%s: photographed" % words)
    return pw.result()


if __name__ == "__main__":
    sys.exit(main())
