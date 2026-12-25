#!/usr/bin/env python3
"""Pictures of windows for a person to judge, 1366 x 768, one step per run.

    tests/apps/look2.py STEP OUT_DIR

STEP: prefs, report, fukui-make, details-space, fukui, densitymap, mos,
wireframe or metadyn. ECCE_TEST_HOME and ECCE_TEST_WRAPPERS name the installed
tree. Private display and state folder (isolate.py). It judges nothing: exit 0
only says that every picture of the step was taken. A shell loop over the steps runs
all; the umbrella windows come from umbrella_panel_test.py --look.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402
import orca_mo_test as omo   # noqa: E402
import progress_box_test as pb   # noqa: E402

SCREEN = "1366x768x24"
MODIAGRAM = os.path.join(ROOT, "tests", "modiagram", "fixtures")
FUKUI = os.path.join(ROOT, "tests", "tdat", "fukui-fixtures")
PDB = os.path.join(ROOT, "tests", "dock", "fixtures", "1iep.pdb")
PROFILE = {
    "format": "ecce-configuration", "version": 3,
    "dataServers": [{"name": "Course server", "url": "https://ecce.example.org:8096",
                     "username": "student", "tlsCertificatePem": ""}],
    "computeResources": [{
        "name": "cluster", "host": "cluster.example.org", "vendor": "Unspecified",
        "model": "Unspecified", "processor": "Unspecified", "processors": 512, "nodes": 16,
        "allocationAccounts": 1, "queueManager": "Slurm",
        "codes": [{"name": "GROMACS", "program": "/opt/gmx/bin/gmx",
                   "modules": ["GCC/13", "GROMACS/2024"], "setup": "ulimit -s unlimited",
                   "command": "", "environment": "OMP_NUM_THREADS 4"}],
        "queues": [{"name": "batch", "minProcessors": 1, "maxProcessors": 128, "maxCPU": 2880,
                    "maxMemory": 0, "minScratch": 0, "defProcessors": 8, "defRun": 60,
                    "defMemory": 0, "defScratch": 0, "memUnits": "MB", "requestLines": ""}]}]}

missing = []


def snap(display, out, name):
    path = os.path.join(out, name + ".png")
    subprocess.run(["import", "-display", display.name, "-window", "root", path],
                   timeout=60, check=False)
    note(path)


def note(path):
    good = os.path.exists(path) and os.path.getsize(path) > 3000
    if not good:
        missing.append(os.path.basename(path))
    print("%s %s" % ("picture" if good else "NO PICTURE", path))


def organizer(display, data, work, steps, layout="normal"):
    """steps: (command or None, seconds, picture or None)."""
    home = os.environ["ECCE_REALUSERHOME"]
    prefs = os.path.join(home, ".ECCE", "EcceGlobal")
    os.makedirs(os.path.dirname(prefs), exist_ok=True)
    with open(prefs, "a") as handle:
        handle.write("WindowsAndTabs.Layout:\t%s\n" % layout)
    cmds = os.path.join(work, "commands")
    open(cmds, "w").close()

    def inspect(disp):
        for command, seconds, picture in steps:
            if command:
                with open(cmds, "a") as handle:
                    handle.write(command + "\n")
            time.sleep(seconds)
            if picture:
                snap(disp, OUT, picture)

    result = apps.run(display, "organizer", windowTimeout=90, settle=20,
                      env={"ECCE_ONE_PROCESS": "1", "ECCE_TEST_ORGANIZER": cmds,
                           "ECCE_LOCAL_DATA": data, "ECCE_FEEDBACK_STDERR": "1"},
                      inspect=inspect)
    log = result.log or ""
    with open(os.path.join(OUT, STEP + "-program.log"), "w") as handle:
        handle.write(log)
    for line in log.splitlines():
        if "ECCE_TEST_ORGANIZER:" in line:
            print("  " + line.strip()[:400])


def project(data, name="look"):
    path = os.path.join(data, "users", "local", name)
    os.makedirs(path, exist_ok=True)
    shutil.copy(pb.PROJECT_META, os.path.join(path, ".ecce-meta"))
    return path


def stepPrefs(display, data, work):
    profile = os.path.join(work, "course.json")
    with open(profile, "w") as handle:
        json.dump(PROFILE, handle)
    organizer(display, data, work, [
        ("prefs open", 5, "prefs"),
        ("prefs loadconfig", 6, "load-configuration-file")])
    # A second start: no hook can press Cancel in the toolkit's own dialog.
    organizer(display, data, work, [
        ("prefs open", 5, None),
        ("prefs loadconfig " + profile, 6, "load-configuration-review")])


def stepReport(display, data, work):
    # 13000: ewxApp::ID_REPORT_PROBLEM, the Help menu's item.
    organizer(display, data, work, [("menu 13000", 45, "report-a-problem"),
                                    ("answer cancel", 3, None)])


def stepFukuiMake(display, data, work):
    url = omo.makeCalc(data, "h2co", source=os.path.join(FUKUI, "h2co"))
    organizer(display, data, work, [
        ("select " + url.rstrip("/"), 6, None),
        ("fukui " + url.rstrip("/"), 10, "fukui-create"),
        ("select " + url.rstrip("/") + "_electron_removed", 6, "fukui-made-ion")])


def stepDetailsSpace(display, data, work):
    calc = pb.makeCalc(project(data), "water with space", "created", None)
    meta = os.path.join(calc, ".ecce-meta")
    text = open(meta).read().replace("ecce:application\t\tNWChem",
                                     "ecce:application\t\tORCA")
    open(meta, "w").write(text)
    organizer(display, data, work, [
        ("start CalculationEditor file://" + calc.replace(" ", "%20"), 25, "space-setup"),
        ("setup info", 2, None),
        ("setup theory", 8, "space-theory-details"),
        ("setup info", 2, None),
        ("setup runtype", 8, "space-runtype-details")])


def builder(display, url, work, tag, scene, panel):
    out = os.path.join(work, tag)
    shot = os.path.join(OUT, tag + ".png")
    res = omo.runBuilder(display, url, out, scene, shot=shot, mode="detail", panel=panel)
    with open(os.path.join(OUT, tag + "-program.log"), "w") as handle:
        handle.write(res.log or "")
    for extra in sorted(os.listdir(out)):
        if extra.endswith(".txt") and extra != "metrics.txt":
            shutil.copy(os.path.join(out, extra), os.path.join(OUT, tag + "-" + extra))
    note(shot)


def stepFukui(display, data, work):
    url = omo.makeCalc(data, "h2co", source=os.path.join(FUKUI, "h2co"))
    field = "mofield %s\nmopanel d\nmosurf s\nmotable t\nviewall\nhold 1\n"
    builder(display, url, work, "fukui-minus-frontier", field % "Fukui f- (from the HOMO)", "MOs")
    calc = url[len("file://"):].rstrip("/")
    for ion in ("_electron_added", "_electron_removed"):
        shutil.copytree(os.path.join(FUKUI, "h2co" + ion), calc + ion)
    builder(display, url, work, "fukui-minus", field % "Fukui f-", "MOs")


def benzene(data):
    return omo.makeCalc(data, "benzene", source=os.path.join(MODIAGRAM, "orca-benzene"))


def stepDensityMap(display, data, work):
    url = benzene(data)
    for tag, more in (("densitymap-sum-as-opened", ""),
                      ("densitymap-sum-homo", "dmstep 21\nhold 2\n"),
                      ("densitymap-sum-a-single-mo", "dmstep 1\nhold 2\n")):
        builder(display, url, work, tag, "dmshow 2\nhold 2\n" + more + "dmstate\nhold 1\n",
                "Density Map")


def stepMos(display, data, work):
    builder(display, benzene(data), work, "mos-column", "mopanel compute\nmotable t\nhold 1\n", "MOs")
    url = omo.makeCalc(data, "crco6", source=os.path.join(MODIAGRAM, "orca-crco6"))
    builder(display, url, work, "mos-column-crco6", "mopanel compute\nmotable t\nhold 1\n", "MOs")


def stepWireframe(display, data, work):
    pdb = os.path.join(work, "1iep.pdb")
    shutil.copy(PDB, pdb)
    script = os.path.join(work, "script")
    with open(script, "w") as handle:
        handle.write("\n".join(("wait 4000", "style Wireframe", "wait 2500",
                                "saveimage %s/wireframe-image.png 1 white" % OUT,
                                "wait 60000", "quit")) + "\n")
    res = apps.run(display, "builder", args=(pdb,), windowTimeout=90, settle=45,
                   env={"ECCE_BUILDER_SCRIPT": script, "ECCE_FEEDBACK_STDERR": "1",
                        "ECCE_TEST_DIALOG_CLOSE": "1"},
                   inspect=lambda disp: snap(disp, OUT, "wireframe-window"))
    with open(os.path.join(OUT, "wireframe-program.log"), "w") as handle:
        handle.write(res.log or "")
    note(os.path.join(OUT, "wireframe-image.png"))


def stepMetadyn(display, data, work):
    calc = pb.makeCalc(project(data), "water metadyn", "ready", None)
    meta = os.path.join(calc, ".ecce-meta")
    text = open(meta).read()
    text = re.sub(r"(ecce:application\t\t)[^\n]*", r"\g<1>Metadynamics", text)
    open(meta, "w").write(text)
    # An editor with an input file keeps the stored values, which are
    # another program's here; without one it starts from its own defaults.
    shutil.rmtree(os.path.join(calc, "Inputs"), ignore_errors=True)
    for which in ("theory", "runtype"):
        res = apps.run(display, "metadyn",
                       args=("-context", "file://" + calc.replace(" ", "%20")),
                       windowTimeout=60, settle=20,
                       env={"ECCE_METADYN_DETAILS": which, "ECCE_FEEDBACK_STDERR": "1"},
                       inspect=lambda disp: snap(disp, OUT, "metadyn-" + which))
        with open(os.path.join(OUT, "metadyn-%s-program.log" % which), "w") as handle:
            handle.write(res.log or "")


STEPS = {"prefs": stepPrefs, "report": stepReport, "fukui-make": stepFukuiMake,
         "details-space": stepDetailsSpace, "fukui": stepFukui, "densitymap": stepDensityMap,
         "mos": stepMos, "wireframe": stepWireframe, "metadyn": stepMetadyn}


def main():
    for tool in ("Xvfb", "import", "xwininfo"):
        if not shutil.which(tool):
            print("SKIP: no " + tool)
            return 77
    print(isolate.describe(isolate.apply(apps.INSTALL)))
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="look2-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = SCREEN
    try:
        with xdisplay.Display(screen=SCREEN) as display:
            print("display " + display.name)
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            try:
                STEPS[STEP](display, data, work)
            finally:
                subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                               env=display.env(), timeout=120)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("missing: " + " ".join(missing) if missing else "all taken")
    return 1 if missing else 0


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in STEPS:
        sys.exit(__doc__)
    STEP, OUT = sys.argv[1], os.path.abspath(sys.argv[2])
    os.makedirs(OUT, exist_ok=True)
    sys.exit(main())
