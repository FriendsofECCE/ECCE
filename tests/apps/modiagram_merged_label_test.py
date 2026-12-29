#!/usr/bin/env python3
"""A fragment level that holds two irreps names both (#1582).

    tests/apps/modiagram_merged_label_test.py

SF6 (ECCE-QM B3LYP/def2-SVP, tests/ecceqm/fixtures/sf6) with S2 picked: in
the "6 F combinations" column the F 2p sets e_g and t1u are one level of
five orbitals (their extended Hueckel energies are equal), and its label
must say "eg + t1u", not "t1u".  The fixture's chemsys.mvm holds the optimised
geometry (S-F 1.593 A, the run's last GEOMTRACE step), the one its MOs belong
to: at the starting 1.710 A the e_g and t1u sets are 2.6e-4 Eh apart, two
levels, and nothing is merged.  Checked on every level of both fragment
columns: the irreps a label names add up to the level's degeneracy.

Same isolation as modiagram_panel_test.py.  Exit 77 (skip) without an
install or Xvfb.
"""
import os
import re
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

SF6 = os.path.join(os.path.dirname(HERE), "ecceqm", "fixtures", "sf6")
#  Mulliken letter -> dimension of the irrep.
DIM = {"a": 1, "b": 1, "e": 2, "t": 3, "g": 4, "h": 5}


def columns(dump):
    """{column name: [(label, degeneracy), ...]} from an ECCE_MODIAGRAM_DUMP."""
    cols, cur = {}, None
    for line in dump.splitlines():
        m = re.match(r"column (\S+)", line)
        if m:
            cur = cols.setdefault(m.group(1), [])
            continue
        m = re.match(r"  level \d+ .* label=(.*?) character=.* degeneracy=(\d+)", line)
        if m and cur is not None:
            cur.append((m.group(1), int(m.group(2))))
    return cols


def irrepDimension(label):
    """Total dimension of the irreps a label names, or None if it is not
    made of irrep names (a shell such as "3p", "FO2-4")."""
    label = re.sub(r" \(FO[^)]*\)$", "", label)
    total = 0
    for part in label.split(" + "):
        m = re.fullmatch(r"([abethg])[0-9]*[gu]?['\"]*", part.strip().lower())
        if not m:
            return None
        total += DIM[m.group(1)]
    return total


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
    work = tempfile.mkdtemp(prefix="modiagram-merged-",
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
            url = base.makeCalc(data, "sf6", source=SF6)
            out = os.path.join(work, "run")
            dumpPath = os.path.join(work, "sf6.dump")
            result = base.runBuilder(display, url, out, "hold 3\n", panel="MO Diagram",
                                     extraEnv={"ECCE_MODIAGRAM_PICK": "S2",
                                               "ECCE_MODIAGRAM_DUMP": dumpPath})
            check(not result.crashed, "the Builder did not crash")
            dump = open(dumpPath).read() if os.path.exists(dumpPath) else ""
            check(dump != "", "the diagram was dumped")
            cols = columns(dump)
            for side in ("left", "right"):
                print("%s: %s" % (side, cols.get(side)))
            right = cols.get("right", [])
            five = [lab for lab, deg in right if deg == 5]
            check(len(five) == 1 and re.sub(r" \(FO[^)]*\)$", "", five[0]) == "eg + t1u",
                  "the five-fold F 2p level is labelled \"eg + t1u\" (five-fold: %s; right column: %s)"
                  % (five, right))
            for side in ("left", "right"):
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
