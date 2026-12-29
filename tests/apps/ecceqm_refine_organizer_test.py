#!/usr/bin/env python3
"""Organizer "Follow-up Calculations > Refine Ensemble with ECCE-QM..." (#1590 stage 2b).

A stored ensemble (GEOMTRACE + CONFREL, six butane conformers, the fixture of
ensemble_patterns_test) offers the item in its right-click menu; the hook
`refineensemble SOURCE TEMPLATE|-` makes the calculation without the editor
(a template stands in for the setup the user makes there): run type "Refine
Ensemble (Energy)", the lowest member's structure, Ready, and a saved input
whose ensemble block holds the six members with their source energies.  The
file ensemble.xyz is also stored as an input, and a second Save (a new deck)
stages it again.  Without a template (the menu item's own path) the code is
the one whose registration says refinesEnsemble: the hook with "-" makes an
ECCE-QM calculation and asks for the Calculation Editor on it.

    tests/apps/ecceqm_refine_organizer_test.py     own Xvfb, services, local data

Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
FIX = os.path.join(HERE, "fixtures")
PROJECT_META = os.path.join(HERE, "..", "..", "tools", "screenshots", "data",
                            "project.ecce-meta")
failures = []


def check(ok, what, log=""):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        print("\n".join("      | " + l[-300:] for l in log.splitlines()[-15:]))


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return SKIP
    try:
        settings = isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    print(isolate.describe(settings), flush=True)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    os.environ.pop("DISPLAY", None)
    work = tempfile.mkdtemp(prefix="refineens-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    for name, fix in (("conf", "crest-butane-ensemble"), ("tpl", "calc-h2-rigidscan-ecceqm"),
                      ("bare", "crest-butane-ensemble")):
        shutil.copytree(os.path.join(FIX, fix), os.path.join(project, name), symlinks=True)
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_TEST_ORGANIZER_NOLAUNCH"] = "1"
    cmds = os.path.join(work, "refine.commands")
    conf = "file://" + os.path.join(project, "conf")
    tpl = "file://" + os.path.join(project, "tpl")
    bare = "file://" + os.path.join(project, "bare")
    with open(cmds, "w") as h:
        h.write("menulabels %s\n" % conf)
        h.write("refineensemble %s %s\n" % (conf, tpl))
        h.write("refineensemble %s -\n" % bare)
    made = os.path.join(project, "conf_refine")
    deck = os.path.join(made, "Inputs", "ecceqm.qmin")
    bareMade = os.path.join(project, "bare_refine")

    def drive(_display):
        end = time.time() + 120
        while time.time() < end and not (os.path.exists(deck) and
                                          "refineensemble %s -: " % bare in apps.log_so_far()):
            time.sleep(1)
        time.sleep(5)

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = apps.run(display, "organizer", windowTimeout=60, settle=10,
                              env={"ECCE_TEST_ORGANIZER": cmds}, inspect=drive)
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    log = result.log or ""
    check(not result.crashed, "the Organizer did not crash", log)
    menus = re.findall(r"ECCE_TEST_ORGANIZER: menulabels .*?: (.*)$", log, re.M)
    check(bool(menus) and "Follow-up Calculations/Refine Ensemble with ECCE-QM..." in menus[0],
          "the ensemble's menu offers Refine Ensemble with ECCE-QM", menus[0] if menus else log)
    text = open(deck).read() if os.path.exists(deck) else ""
    check("runtype refine_energy" in text, "its deck has the run type refine_energy", log)
    block = re.search(r"^ensemble\n(.*?)^end$", text, re.M | re.S)
    members = re.findall(r"^member (\d+) source_energy_kcal (\S+)$", block.group(1) if block else "", re.M)
    check([m[0] for m in members] == [str(k) for k in range(1, 7)],
          "the ensemble block has six members, numbered in rank order", text[-600:])
    check(bool(members) and abs(float(members[0][1])) < 1e-9 and
          abs(float(members[1][1]) - 0.688) < 1e-3 if len(members) > 1 else False,
          "the lowest member comes first, at 0, the next at 0.688 kcal/mol", str(members))
    said = re.findall(r"^ECCE_TEST_ORGANIZER: refineensemble \S+ -: (.*)$", log, re.M)
    check(bool(said) and said[0].startswith("Made bare_refine"),
          "without a template the registered refining code makes the calculation",
          said[0] if said else log)
    meta = os.path.join(bareMade, ".ecce-meta")
    app = open(meta, encoding="latin-1").read() if os.path.exists(meta) else ""
    check(re.search(r"ecce:application\s+ECCE-QM$", app, re.M) is not None,
          "that calculation is an ECCE-QM one", app[:400])
    check(re.search(r"^ECCE_TEST_ORGANIZER: startApp CalculationEditor .*bare_refine", log, re.M)
          is not None, "and the Calculation Editor is asked for on it", log)
    kept = os.path.exists(os.path.join(made, "Inputs", "ensemble.xyz"))
    check(kept, "ensemble.xyz is stored among the inputs", log)
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
