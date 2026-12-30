#!/usr/bin/env python3
"""The terminal stays quiet unless ECCE_DIAG is set.

    tests/apps/quiet_terminal_test.py

apps.run sets ECCE_DIAG=1 for every app; here it is removed.  A Builder
stepping through the frames of a periodic trajectory (a cell for each frame)
and an Organizer selecting calculations must then write none of: the
"Point ... a1 : ..." lines (once per frame), "[GL] ...", "ORGANIZER: refresh"
and "Organizer: example kept:".  With ECCE_DIAG=1 the "[GL]" line is there, so
a quiet run is the switch and not a broken capture.  Exit 77 (skip) without an
install or Xvfb.
"""
import os
import re
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data", "project.ecce-meta")
SRC = os.path.join(HERE, "fixtures", "calc-water-opt")
CELL = ["6.0 0.0 0.0", "0.0 6.0 0.0", "0.0 0.0 6.0"]
NOISE = re.compile(r"^(Point\b.*|\[GL\] .*|ORGANIZER: refresh.*|"
                   r"Organizer: example kept:.*)$", re.M)
failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + str(detail)) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def periodic(calc):
    """The water trajectory with a cell and one LATTICEVEC table per frame."""
    mvm = os.path.join(calc, "Parameters", "chemsys.mvm")
    text = open(mvm).read()
    lat = "lattice_vectors: \n" + "\n".join(" " + r for r in CELL) + "\n"
    open(mvm, "w").write(text.replace("num_atoms:", lat + "num_atoms:", 1))
    steps = len(re.findall(r"<step ", open(os.path.join(calc, "Props", "GEOMTRACE")).read()))
    out = ['<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
           '<tsvectable columnLabel="Vector" columnLabels="X Y Z" columns="3" '
           'name="LATTICEVEC" rowLabel="Geometry Step" rowLabels="0 1 2" rows="3" '
           'units="Angstrom" vectorLabel="Coordinate" vectors="1">']
    for n in range(steps):
        vals = " ".join(str(float(v) + 0.01 * n) for r in CELL for v in r.split())
        out.append('  <step number="%d">%s</step>' % (n + 1, vals))
    out.append("</tsvectable>\n")
    open(os.path.join(calc, "Props", "LATTICEVEC"), "w").write("\n".join(out))
    return steps


def noise(log):
    return NOISE.findall(log or "")


def builder(display, quiet):
    """The Builder's stderr, stepping through the frames of a periodic trace."""
    name = "quiet-periodic"
    calc = os.path.join(fixture.stateHome(), "quiet-terminal", name)
    shutil.rmtree(calc, ignore_errors=True)
    shutil.copytree(os.path.join(HERE, "fixtures", "calc-water-opt"), calc, symlinks=True)
    steps = periodic(calc)
    url, error = fixture.install(name, source_dir=calc)
    if not check(not error, "the periodic trajectory is installed", error):
        return None
    work = os.path.join(fixture.stateHome(), "quiet-terminal", "scene")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    scene = os.path.join(work, "scene")
    with open(scene, "w") as h:
        h.write("\n".join(["gtfocus"] + ["gtframe %d" % i for i in range(steps)] +
                          ["gtframe 0", ""]))
    auth = fixture.authFile(os.path.join(fixture.stateHome(), ".ECCE", "auth.pipe"),
                            user=fixture.USER)
    # [GL] is printed only when the renderer line differs from the state file,
    # and the loud control run before this one has just written it.
    glState = os.path.join(fixture.stateHome(), ".ECCE", "gl-renderer")
    if os.path.exists(glState):
        os.remove(glState)
    try:
        result = apps.run(
            display, "builder", args=("-pipe", auth, "-context", url),
            windowTimeout=120, settle=90,
            env={"ECCE_VIEWER_SCENE": scene, "ECCE_VIEWER_SCENE_OUT": work,
                 "ECCE_VIEWER_SCENE_HOLD": "1", "ECCE_REALUSER": fixture.USER,
                 "ECCE_OPEN_PANEL": "Geometry Trace"},
            unset=("ECCE_DIAG", "ECCE_TIMING") if quiet else ("ECCE_TIMING",))
    finally:
        fixture.remove(name)
    log = result.log or ""
    shown = len(re.findall(r"^GTSTRESS: step ", log, re.M))
    # The made-up water trace gives no per-frame cell to GTStepCmd, so the
    # Point lines it printed are not provoked here; [GL] is what proves the
    # quiet default. Reported, not checked, so a real periodic fixture can
    # turn it into a check later.
    print("info  quiet=%s: %d GTSTRESS lines for %d frames" % (quiet, shown, steps + 1))
    check(not result.crashed, "the Builder ran (quiet=%s)" % quiet,
          "CRASHED (%s)" % result.signalName)
    check(not os.path.exists(os.path.join(work, "FAILED")),
          "the Builder stepped through %d frames (quiet=%s)" % (steps, quiet),
          open(os.path.join(work, "FAILED")).read() if os.path.exists(
              os.path.join(work, "FAILED")) else "")
    return log


def organizer(display):
    data = tempfile.mkdtemp(prefix="ecce-quiet-data-")
    work = tempfile.mkdtemp(prefix="ecce-quiet-")
    try:
        project = os.path.join(data, "users", "local", "quiet")
        os.makedirs(project)
        shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
        names = ["c1", "c2", "c3"]
        for n in names:
            shutil.copytree(SRC, os.path.join(project, n), symlinks=True)
        u = "file://" + project
        cmds = os.path.join(work, "commands")
        open(cmds, "w").close()

        def send(line, wait=1.5):
            with open(cmds, "a") as h:
                h.write(line + "\n")
            time.sleep(wait)

        def drive(_display):
            send("select " + u, 3)
            for n in names:
                send("select %s/%s" % (u, n), 2)
            send("select " + u, 2)

        result = apps.run(display, "organizer", windowTimeout=60, settle=30,
                          env={"ECCE_TEST_ORGANIZER": cmds, "ECCE_ORGANIZER_OPEN": u,
                               "ECCE_LOCAL_DATA": data}, inspect=drive,
                          unset=("ECCE_DIAG", "ECCE_TIMING"))
        check(not result.crashed, "the Organizer ran", "CRASHED (%s)" % result.signalName)
        return result.log or ""
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    import isolate
    import xdisplay

    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    if not apps.installed("builder") or not apps.installed("organizer"):
        print("SKIP  no installed builder or organizer")
        return 77
    settings = isolate.apply(apps.INSTALL)
    isolate.killLeftovers(settings["ECCE_REALUSERHOME"])
    os.environ["ECCE_NO_REAP"] = "1"

    xdisplay.SCREEN = "1366x768x24"
    with xdisplay.Display() as display:
        log = []
        apps.startServices(display, log)
        try:
            if not all(apps.serviceState(display).values()):
                print("FAIL  services did not come up: %s" % log)
                return 1
            fixture.ensureRealUserAccount()
            restore = fixture.settleUpgradeNotices()
            try:
                # With ECCE_DIAG the switch is on: the [GL] line must appear.
                loud = builder(display, quiet=False)
                check(loud is not None and re.search(r"^\[GL\] ", loud, re.M),
                      "with ECCE_DIAG=1 the Builder prints its [GL] line")
                # Information only: old code prints Point lines in every run, so
                # this shows whether the periodic cell reached GTStepCmd at all.
                if loud is not None:
                    print("info  with ECCE_DIAG=1: %d Point lines, %d GTSTRESS lines"
                          % (len(re.findall(r"^Point ", loud, re.M)),
                             len(re.findall(r"^GTSTRESS: step ", loud, re.M))))
                for what, text in (("Builder", builder(display, quiet=True)),
                                   ("Organizer", organizer(display))):
                    if text is None:
                        continue
                    found = noise(text)
                    check(not found, "%s: no diagnostic lines without ECCE_DIAG" % what,
                          "\n      ".join(found[:8]))
            finally:
                restore()
        finally:
            apps.stopServices(display)
    print("FAILED" if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
