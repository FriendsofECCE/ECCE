#!/usr/bin/env python3
"""A GROMACS run as a workflow step (#1193), through the Organizer's
ECCE_TEST_ORGANIZER hook.

    tests/apps/workflow_gromacs_test.py

A GROMACS run made from the water fixture is copied into a workflow.  A second
GROMACS step and an xTB step are made from it: the GROMACS step is a copy with
the topology and settings (and the structure of the run once it has one), the
xTB step takes the run's structure.  An xTB step as the source of a GROMACS
step is refused with a sentence that names the topology, and so is a GROMACS
step with no source; nothing is left in the workflow by either.  A finished run
is stood in for by a final .gro in Outputs/ and the state Completed: what a step
takes from it, a step that cannot, deletes in a workflow and in a study, and
files that cannot be stored in a study.  Same installed tree and isolation as
workflow_test.py.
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


def session(display, work, name, commands):
    """One Organizer over `commands`: [(command, answer)] in order, or None."""
    script = os.path.join(work, name)
    with open(script, "w") as handle:
        handle.write("\n".join(commands) + "\n")
    result = apps.run(display, "organizer", windowTimeout=60, settle=150,
                      env={"ECCE_TEST_ORGANIZER": script},
                      ready=apps.organizer_done(script))
    log = result.log or ""
    if result.crashed:
        wt.fail(name, "CRASHED (%s)" % result.signalName, log)
        return None
    answers, at = [], 0
    for command in commands:
        found = re.compile(r"^ECCE_TEST_ORGANIZER: %s: (.*)$" % re.escape(command),
                           re.M).search(log, at)
        at = found.end() if found else at
        answers.append(found.group(1) if found else "no answer")
        print("      %s -> %s" % (command.replace(work, "~")[:200],
                                  answers[-1].replace(work, "~")[:200]))
    return answers


def final_gro(path):
    """The fixture's water as a run would leave it: moved, a larger box, and
    velocities."""
    lines = open(os.path.join(FIX, "conf.gro")).read().splitlines()
    n = int(lines[1])
    out = lines[:2]
    for line in lines[2:2 + n]:
        xyz = [float(line[20 + 8 * k:28 + 8 * k]) + 0.01 for k in range(3)]
        out.append(line[:20] + "".join("%8.3f" % x for x in xyz) + "  0.1234" * 3)
    out.append("%10.5f%10.5f%10.5f" % (3.2, 3.2, 3.2))
    text = "\n".join(out) + "\n"
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as handle:
        handle.write(text)
    return text


def run_after(display, data, work):
    """What a step takes from a finished run, deletes, and failed imports."""
    root = os.path.join(data, "users", "local")
    project = os.path.join(root, "after")
    os.makedirs(project)
    shutil.copy(wt.PROJECT_META, os.path.join(project, ".ecce-meta"))
    proj = "file://" + root + "/after"
    wf = proj + "/Workflow"
    flow = os.path.join(project, "Workflow")
    files = "%s/gromacs.mdp %s/conf.gro %s/topol.top" % (FIX, FIX, FIX)
    tpr = os.path.join(work, "ready.tpr")
    with open(tpr, "w") as handle:
        handle.write("not a real one\n")

    def step(kind, name, source, extra=""):
        return "workflowstep %s %s %s %s/%s%s" % (wf, kind, name, wf, source, extra)

    def here(name):
        return os.path.exists(os.path.join(flow, name, ".ecce-meta"))

    if not session(display, work, "make the runs", [
            "new %s workflow" % proj,
            "new %s gromacs_md_study" % proj,
            "gmxrun %s %s" % (proj, files),
            "gmxrun %s - - - %s" % (proj, tpr),
            "workflowcopy %s %s/gromacs gmx-1" % (wf, proj),
            "workflowcopy %s %s/ready tpr-1" % (wf, proj)]):
        return
    final = final_gro(os.path.join(flow, "gmx-1", "Outputs", "final.gro"))
    final_gro(os.path.join(flow, "tpr-1", "Outputs", "final.gro"))

    got = session(display, work, "steps before and after the run ends", [
        step("gromacs_md_run", "late", "gmx-1"),
        step("gromacs_md_run", "tpr-late", "tpr-1"),
        step("xtb_es", "far", "gmx-1", " cluster=9999,4"),
        step("xtb_es", "near", "gmx-1", " cluster=1,4"),
        "setstate %s/gmx-1 completed" % wf,
        "setstate %s/tpr-1 completed" % wf,
        "idle 6000",
        step("gromacs_md_run", "now", "gmx-1"),
        step("gromacs_md_run", "tpr-now", "tpr-1"),
        step("gromacs_md_run", "tpr-again", "tpr-1", " nogeom")] +
        ["workflowstate %s %s/%s" % (wf, wf, n) for n in
         ("late", "now", "tpr-late", "tpr-now", "tpr-again", "far", "near")] +
        ["workflowlaunchstep %s %s/far" % (wf, wf),
         step("crest_es", "cr", "gmx-1", " cluster=1,4"),
         "workflowinfo %s" % wf])
    if got:
        state = dict(zip(("late", "now", "tpr-late", "tpr-now", "tpr-again",
                          "far", "near"), got[10:17]))

        def gro(name):
            path = os.path.join(flow, name, "Inputs", "conf.gro")
            return open(path).read() if os.path.exists(path) else ""

        wt.check("a step made after the run has its whole final frame",
                 gro("now") == final, gro("now")[-40:])
        wt.check("a step made before the run ended gets the same: atoms, box and "
                 "velocities", gro("late") == final, gro("late")[-40:])
        wt.check("both are Ready", all("state=ready" in state[n].lower()
                                       for n in ("late", "now")), str(state))
        for name in ("tpr-now", "tpr-late"):
            wt.check("%s cannot continue a ready .tpr: not Ready, and why" % name,
                     "state=created" in state[name].lower() and
                     ".tpr" in state[name], state[name])
        wt.check("the same step without Final geometry is Ready",
                 "state=ready" in state["tpr-again"].lower(), state["tpr-again"])
        carry = [subprocess.run(["grep", "-A1", "workflow.carry",
                                 os.path.join(flow, n, ".ecce-meta")],
                                capture_output=True, text=True).stdout
                 for n in ("far", "near")]
        wt.check("a cluster that cannot be cut keeps the step waiting, with why",
                 "state=created" in state["far"].lower() and
                 "not in the structure" in state["far"] and
                 "geometry" in carry[0], "%s %s" % (state["far"], carry[0]))
        wt.check("one that can be cut ends the waiting",
                 "geometry" not in carry[1] and
                 state["near"].endswith("notready="),
                 "%s %s" % (state["near"], carry[1]))
        wt.check("a launch of the waiting step says why",
                 "not in the structure" in got[17], got[17])
        wt.check("CREST from a cluster is made, after its xTB optimisation",
                 got[18].startswith("ok") and "xtb-1>cr" in got[19],
                 "%s %s" % (got[18], got[19]))

    # This CREST step cannot be made: its name is longer than a name may be.
    got = session(display, work, "a CREST step that fails", [
        step("crest_es", "c" * 300, "gmx-1", " cluster=1,4"), "workflowinfo %s" % wf])
    if got:
        wt.check("a CREST step that cannot be made leaves no xTB step",
                 got[0].startswith("error") and not here("xtb-2") and
                 "xtb-2" not in got[1], "%s %s" % (got[0], got[1][-200:]))

    delete = "delete %s/d-1" % wf
    for kind in ("gromacs_md_run", "xtb_es"):
        got = session(display, work, "delete before %s" % kind, [
            step("gromacs_md_run", "d-1", "gmx-1"), step(kind, "d-2", "d-1"),
            "setstate %s/d-2 running" % wf, delete, "workflowinfo %s" % wf,
            "delete %s/d-2" % wf, "setstate %s/d-2 ready" % wf,
            "delete %s/d-2" % wf])
        what = "%s after a deleted GROMACS step" % kind
        if got:
            wt.check(what + " stays and loses its link",
                     got[3].startswith("ok") and "d-2" not in got[3] and
                     not here("d-1") and "d-2" in wt.steps(got[4][3:]) and
                     "d-1" not in got[4], "%s %s" % (got[3], got[4]))
            wt.check("a running step itself is not deleted",
                     got[5].startswith("error") and got[7].startswith("ok"),
                     "%s %s" % (got[5], got[7]))
        for name in ("d-1", "d-2"):     # a failed run must not spoil the next
            shutil.rmtree(os.path.join(flow, name), ignore_errors=True)

    study = [d for d in os.listdir(project) if "tudy" in d][0]
    url = "%s/%s" % (proj, study)
    folder = os.path.join(project, study)

    def tasks():
        return sorted(d for d in os.listdir(folder)
                      if os.path.exists(os.path.join(folder, d, ".ecce-meta")))

    # Storing it fails: "<name>.gmxtop" is longer than a file name may be.
    long_top = os.path.join(work, "t" * 251 + ".top")
    shutil.copy(os.path.join(FIX, "topol.top"), long_top)
    before = tasks()
    got = session(display, work, "study files that cannot be stored", [
        "gmxstudyfiles %s optimize %s/gromacs.mdp %s/conf.gro %s" %
        (url, FIX, FIX, long_top)])
    if got:
        wt.check("files that cannot be stored are an error and leave no task",
                 got[0].startswith("error") and tasks() == before,
                 "%s %s" % (got[0], tasks()))
        for name in set(tasks()) - set(before):
            shutil.rmtree(os.path.join(folder, name))

    add = "gmxstudyfiles %s %%s %s" % (url, files)
    got = session(display, work, "a study", [add % k for k in
                                    ("optimize", "equilibrate", "dynamics")])
    if not got or not all(a.startswith("ok ") for a in got):
        return wt.fail("a study", str(got))
    names = [a.split()[1].rstrip("/").rsplit("/", 1)[1] for a in got]
    first = "delete %s/%s" % (url, names[0])
    last = "%s/%s" % (url, names[2])
    got = session(display, work, "delete in a study", [
        "setstate %s running" % last, first, "setstate %s ready" % last,
        first])
    if got:
        wt.check("a study task before a running one is not deleted",
                 got[1].startswith("error"), got[1])
        wt.check("the question names every task that goes",
                 got[3].startswith("ok") and all(n in got[3] for n in names),
                 got[3])
        wt.check("and they go, no others", tasks() == before, str(tasks()))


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
            run_after(display, data, work)
        finally:
            stop = os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")
            subprocess.run([stop], env=display.env(), timeout=120)
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(wt.failures) if wt.failures else "PASSED")
    return 1 if wt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
