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
names add up to the level's degeneracy.  The centre column took the same
labels for its Oh-degenerate levels ("9e nb" on three orbitals, #1607) and
gets the same check.

Same isolation as modiagram_merged_label_test.py.  Exit 77 (skip) without
an install or Xvfb.
"""
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import fixture                # noqa: E402
import isolate                # noqa: E402
import xdisplay               # noqa: E402
from modiagram_merged_label_test import columns, irrepDimension  # noqa: E402

CRCO6 = os.path.join(os.path.dirname(HERE), "modiagram", "fixtures", "orca-crco6")
GOLDEN = os.path.join(os.path.dirname(HERE), "modiagram", "expected",
                      "orca-crco6-pick-crc.dump")
NAME = "crco6-one-orbital"


def centreLevels(dump):
    """[(label, degeneracy)] of the centre column; its level lines carry
    tag= and sym= after the label, so columns() does not read them."""
    out, inCentre = [], False
    for line in dump.splitlines():
        if line.startswith("column "):
            inCentre = line.strip() == "column centre"
            continue
        m = re.match(r"  level \d+ .* label=(.*?) tag=.* degeneracy=(\d+)", line)
        if inCentre and m:
            out.append((m.group(1), int(m.group(2))))
    return out


def centreDimension(label):
    """irrepDimension() of a centre label: "9e + 2b2 nb" -> 3; the level
    number, " nb" and "*" are not part of the irrep."""
    label = re.sub(r"( nb|\*)$", "", label.strip())
    if not label:
        return None
    return irrepDimension(" + ".join(re.sub(r"^\d+", "", p.strip())
                                     for p in label.split(" + ")))


def headerLine(dump, key):
    for line in dump.splitlines():
        if line.startswith(key + ": "):
            return line
    return None


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    settings = isolate.apply(apps.INSTALL)
    state = settings["ECCE_REALUSERHOME"]
    isolate.killLeftovers(state)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="modiagram-one-orbital-")
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)

    with xdisplay.Display() as display:
        log = []
        apps.startServices(display, log)
        if not all(apps.serviceState(display).values()):
            apps.stopServices(display)
            print("FAIL: services did not come up: %s" % log)
            return 1
        queues = os.path.join(state, ".ECCE", "Queues")
        os.makedirs(os.path.dirname(queues), exist_ok=True)
        if not os.path.exists(queues):
            open(queues, "w").close()
        fixture.ensureRealUserAccount()
        restore = fixture.settleUpgradeNotices()
        try:
            url, error = fixture.install(NAME, source_dir=CRCO6)
            if error:
                print("FAIL: fixture install: %s" % error)
                return 1
            try:
                prefs = os.path.join(state, ".ECCE", "EcceGlobal")
                os.makedirs(os.path.dirname(prefs), exist_ok=True)
                if not os.path.exists(prefs) or "EcceQmMoDiagram" not in open(prefs).read():
                    with open(prefs, "a") as handle:
                        handle.write("EcceQmMoDiagram:\ttrue\n")
                authPath = os.path.join(state, "auth.pipe")
                fixture.authFile(authPath, port=int(settings["ECCE_DATASERVER_PORT"]))
                out = os.path.join(work, "run")
                os.makedirs(out, exist_ok=True)
                with open(os.path.join(out, "scene"), "w") as handle:
                    handle.write("hold 3\n")
                dumpPath = os.path.join(work, "crco6.dump")
                result = apps.run(display, "builder",
                                  args=("-pipe", authPath, "-context", url),
                                  windowTimeout=120, settle=90,
                                  env={"ECCE_OPEN_PANEL": "MO Diagram",
                                       "ECCE_VIEWER_SCENE": os.path.join(out, "scene"),
                                       "ECCE_VIEWER_SCENE_OUT": out,
                                       "ECCE_MODIAGRAM_PICK": "Cr1,C2",
                                       "ECCE_MODIAGRAM_DUMP": dumpPath,
                                       "ECCE_MODIAGRAM_SHOWCORE": "0",
                                       "ECCE_REALUSER": fixture.USER,
                                       "ECCE_TEST_DIALOG_CLOSE": "1",
                                       "ECCE_TRANSPARENCY_FALLBACK_MS": "0"})
                check(not result.crashed, "the Builder did not crash")
                dump = open(dumpPath).read() if os.path.exists(dumpPath) else ""
                check(dump != "", "the diagram was dumped")
                golden = open(GOLDEN).read()
                for key in ("group", "source"):
                    want = headerLine(golden, key)
                    got = headerLine(dump, key)
                    check(got is not None and got == want,
                          "%s line matches the golden: %r" % (key, got))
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
                centre = centreLevels(dump)
                print("centre: %s" % centre)
                check(len(centre) > 0, "the centre column has levels")
                for lab, deg in centre:
                    d = centreDimension(lab)
                    if d is not None:
                        check(d == deg, "centre level %r: its irreps add up to its %d orbitals"
                              % (lab, deg))
            finally:
                fixture.remove(NAME)
        finally:
            restore()
            apps.stopServices(display)
    if not failures:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
