#!/usr/bin/env python3
"""A fragment level of one orbital is not labelled "e" (#1584).

    tests/apps/modiagram_one_orbital_label_test.py

Cr(CO)6 (ORCA RHF, tests/modiagram/fixtures/orca-crco6) with the Cr1-C2
bond picked: the diagram is labelled in C4v, the subgroup that keeps the
two sides.  The whole-molecule extended Hueckel levels stay Oh-degenerate
(t2g, t1u: three orbitals), and the matched calculation names such a level
"e" although it is e + b2 or e + a1 in C4v.  The fragment levels took their
names from those levels, so single fragment orbitals of Cr(CO)5 and CO read
"e".  Checked on every level of both fragment columns: the irreps a label
names add up to the level's degeneracy.

Same isolation as modiagram_merged_label_test.py.  Exit 77 (skip) without
an install or Xvfb.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import isolate                # noqa: E402
import orca_mo_test as base   # noqa: E402
import xdisplay               # noqa: E402
from modiagram_merged_label_test import columns, irrepDimension  # noqa: E402

CRCO6 = os.path.join(os.path.dirname(HERE), "modiagram", "fixtures", "orca-crco6")


ECCE = "http://www.emsl.pnl.gov/ecce:"


def localMeta(calc):
    """The fixture's metadata lives in the data server's .DAV, which makeCalc
    leaves out; a local calculation reads it from .ecce-meta.  Without a
    mime-type a file in Props is not a property, and the diagram had no
    orbitals to draw."""
    shutil.copy(os.path.join(base.GOOD, ".ecce-meta"), os.path.join(calc, ".ecce-meta"))
    with open(os.path.join(calc, "Props", ".ecce-meta"), "w") as handle:
        for name in sorted(os.listdir(os.path.join(CRCO6, "Props", ".DAV"))):
            handle.write("%s\t%smime-type\t\ttext/xml\n" % (name, ECCE))
    facts = {"charge": "0", "numElectrons": "66", "numAtoms": "13",
             "empiricalFormula": "CrC6O6", "symmetrygroup": "C1",
             "useSymmetry": "false"}
    with open(os.path.join(calc, "Parameters", ".ecce-meta"), "w") as handle:
        for key in sorted(facts):
            handle.write("chemsys.mvm\t%s%s\t\t%s\n" % (ECCE, key, facts[key]))


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="modiagram-one-orbital-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            url = base.makeCalc(data, "crco6", source=CRCO6)
            localMeta(url[len("file://"):])
            out = os.path.join(work, "run")
            dumpPath = os.path.join(work, "crco6.dump")
            result = base.runBuilder(display, url, out, "hold 3\n", panel="MO Diagram",
                                     extraEnv={"ECCE_MODIAGRAM_PICK": "Cr1,C2",
                                               "ECCE_MODIAGRAM_DUMP": dumpPath})
            check(not result.crashed, "the Builder did not crash")
            dump = open(dumpPath).read() if os.path.exists(dumpPath) else ""
            check(dump != "", "the diagram was dumped")
            check("C<sub>4v</sub>" in dump, "the labels are in C4v")
            if "C<sub>4v</sub>" not in dump:
                print("dump head:\n" + "\n".join(l[:200] for l in dump.splitlines()[:8]))
            cols = columns(dump)
            for side in ("left", "right"):
                print("%s: %s" % (side, cols.get(side)))
                check(len(cols.get(side, [])) > 0, "the %s column has levels" % side)
                for lab, deg in cols.get(side, []):
                    d = irrepDimension(lab)
                    if d is not None:
                        check(d == deg, "%s level %r: its irreps add up to its %d orbitals"
                              % (side, lab, deg))
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    if not failures:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
