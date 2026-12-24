#!/usr/bin/env python3
"""A GROMACS run as a workflow step (#1193), through the Organizer's
ECCE_TEST_ORGANIZER hook.

    tests/apps/workflow_gromacs_test.py

A GROMACS run made from the water fixture is copied into a workflow.  A second
GROMACS step and an xTB step are made from it: the GROMACS step is a copy with
the topology and settings (and the structure of the run once it has one), the
xTB step takes the run's structure.  An xTB step as the source of a GROMACS
step is refused with a sentence that names the topology, and so is a GROMACS
step with no source; nothing is left in the workflow by either.  Same installed
tree and isolation as workflow_test.py.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402
import workflow_test as wt   # noqa: E402

SKIP = 77
FIX = os.path.join(os.path.dirname(os.path.dirname(HERE)), "tests", "e2e",
                   "fixtures", "gromacs")


def run(display, data, work):
    root = os.path.join(data, "users", "local")
    project = os.path.join(root, "flows")
    os.makedirs(project)
    shutil.copy(wt.PROJECT_META, os.path.join(project, ".ecce-meta"))
    proj = "file://" + root + "/flows"
    wf = proj + "/Workflow"
    commands = [
        "new %s workflow" % proj,
        "gmxrun %s %s/gromacs.mdp %s/conf.gro %s/topol.top" % (proj, FIX, FIX, FIX),
        "workflowcopy %s %s/gromacs gmx-1" % (wf, proj),
        "workflowstep %s gromacs_md_run gmx-2 %s/gmx-1" % (wf, wf),
        "workflowstep %s xtb_es xtb-1 %s/gmx-1" % (wf, wf),
        "workflowstep %s gromacs_md_run gmx-3 %s/xtb-1" % (wf, wf),
        "workflowstep %s gromacs_md_run gmx-4 -" % wf,
        "workflowstep %s xtb_es xtb-2 %s/gmx-1 cluster=1,4" % (wf, wf),
        "workflowstep %s xtb_es xtb-3 %s/xtb-1 cluster=1,4" % (wf, wf),
        "workflowinfo %s" % wf,
        "workflowstep %s lammps_es lmp-1 -" % wf,
        "workflowstep %s xtb_es xtb-4 %s/lmp-1 cluster=1,4" % (wf, wf),
        "workflowdialogcluster %s xtb_es %s/gmx-1 1 4" % (wf, wf),
        "workflowdialogcluster %s xtb_es %s/xtb-1 1 4" % (wf, wf),
        "workflowdialogcluster %s gromacs_md_run %s/gmx-1 1 4" % (wf, wf),
        "workflowdialogcluster %s xtb_es %s/lmp-1 1 4" % (wf, wf),
        "workflowdialogcluster %s lammps_es %s/lmp-1 1 4" % (wf, wf),
    ]
    script = os.path.join(work, "commands")
    with open(script, "w") as handle:
        handle.write("\n".join(commands) + "\n")
    result = apps.run(display, "organizer", windowTimeout=60, settle=75,
                      env={"ECCE_TEST_ORGANIZER": script})
    log = result.log or ""
    what = "Workflow with GROMACS steps"
    if result.crashed:
        return wt.fail(what, "CRASHED (%s)" % result.signalName, log)

    def answer(prefix):
        return re.findall(r"ECCE_TEST_ORGANIZER: %s.*?: (.*)$" % re.escape(prefix),
                          log, re.M)

    steps = answer("workflowstep")
    info = answer("workflowinfo")
    print("      run: %s, copied: %s" % (answer("gmxrun"), answer("workflowcopy")))
    print("      step answers: %s" % steps)
    if len(steps) != 8 or len(info) != 1:
        return wt.fail(what, "answers: steps %s info %s" % (steps, info), log)
    flow = os.path.join(root, "flows", "Workflow")
    wt.check("a GROMACS step from a GROMACS step is made",
             steps[0].startswith("ok") and
             os.path.exists(os.path.join(flow, "gmx-2", ".ecce-meta")),
             steps[0])
    def inputs(step):
        folder = os.path.join(flow, step, "Inputs")
        return {f: open(os.path.join(folder, f), "rb").read()
                for f in (os.listdir(folder) if os.path.isdir(folder) else ())
                if f.endswith(".gmxtop") or f == "gromacs.mdp"}

    wt.check("its topology and settings are copied",
             len(inputs("gmx-1")) == 2 and inputs("gmx-2") == inputs("gmx-1"),
             "%s, %s" % (sorted(inputs("gmx-1")), sorted(inputs("gmx-2"))))
    wt.check("an xTB step from a GROMACS step is made with its structure",
             steps[1].startswith("ok"), steps[1])
    wt.check("a GROMACS step from an xTB step is refused, naming the topology",
             steps[2].startswith("error") and "topology" in steps[2], steps[2])
    wt.check("a GROMACS step with no source is refused, naming the topology",
             steps[3].startswith("error") and "topology" in steps[3], steps[3])
    wt.check("a cluster step from a GROMACS step is made",
             steps[4].startswith("ok"), steps[4])
    wt.check("a cluster cut from a step that is not GROMACS is refused",
             steps[5].startswith("error") and "GROMACS" in steps[5], steps[5])
    dialogs = answer("workflowdialogcluster")
    if len(dialogs) != 5:
        return wt.fail(what, "dialog answers: %s" % dialogs, log)
    wt.check("the dialog offers a cluster for a quantum step after a GROMACS step",
             dialogs[0].startswith("ok shown=1"), dialogs[0])
    wt.check("its fields give the cluster the step takes, and the dialog says "
             "when the count comes",
             "carry=1,4" in dialogs[0] and "not run yet" in dialogs[0], dialogs[0])
    wt.check("the dialog offers no cluster after a step that is not GROMACS",
             dialogs[1].startswith("ok shown=0"), dialogs[1])
    wt.check("the dialog offers no cluster for a GROMACS step",
             dialogs[2].startswith("ok shown=0"), dialogs[2])
    wt.check("a cluster step from a LAMMPS step is made",
             steps[7].startswith("ok"), steps[7])
    wt.check("the dialog offers a cluster for a quantum step after a LAMMPS step",
             dialogs[3].startswith("ok shown=1"), dialogs[3])
    wt.check("the dialog offers no cluster for a LAMMPS step",
             dialogs[4].startswith("ok shown=0"), dialogs[4])
    names = set(wt.steps(info[0][3:]))
    wt.check("the refused steps left nothing in the workflow",
             names == {"gmx-1", "gmx-2", "xtb-1", "xtb-2"}, str(sorted(names)))
    wt.check("the links run from the first GROMACS step",
             "gmx-1>gmx-2" in info[0] and "gmx-1>xtb-1" in info[0] and "gmx-1>xtb-2" in info[0], info[0])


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
    print(isolate.describe(settings))
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="wfgmx-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    with xdisplay.Display() as display:
        gateway = os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")
        subprocess.run([gateway], env=display.env(), timeout=180)
        try:
            run(display, data, work)
        finally:
            stop = os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")
            subprocess.run([stop], env=display.env(), timeout=120)
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(wt.failures) if wt.failures else "PASSED")
    return 1 if wt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
