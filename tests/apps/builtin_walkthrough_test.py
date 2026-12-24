#!/usr/bin/env python3
"""
The first ECCE-MD and the first ECCE-PW calculation of a new user, headless
(#1031, #1032): New Calculation, Builder, Calculation Editor, Launcher and the
results in the Viewer, with nothing registered and only the settings changed
that the help pages name.

  argon     one argon atom, copied into a box by the default settings
  water     one water molecule, likewise
  si-bands  the help page's silicon in its cell of two atoms, bands along the default path

    tests/apps/builtin_walkthrough_test.py [--case argon|water|si-bands]

BUILTIN_WALK_PNGS=<dir> keeps a PNG of every step.  Installed tree and
isolation as in run_tests.py, always local data.  Exit 77 (skip) without an
install or for a build that offers neither code.
"""
import argparse
import os
import re
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                       # noqa: E402
import fixture                    # noqa: E402
import qe_walkthrough_test as qe  # noqa: E402
import run_tests                  # noqa: E402
import xdisplay                   # noqa: E402

CASES = {
    "argon": dict(
        code="ECCE-MD", deck=".mdin", program="ecce-md",
        builder=["wait 4000", "add Ar Lone 0 0 0", "wait 1500", "info", "expect atoms 1",
                 "save", "wait 4000", "quit"],
        calced=["wait 3000", "ready", "info", "details theory", "wait 3000", "shot theory", "close-details",
                "details runtype", "wait 3000", "shot runtype", "close-details", "wait 1000",
                "button save", "wait 5000", "info", "notes", "shot editor", "quit"],
        props=("TEMPVEC", "PRESSVEC", "GEOMTRACE", "MDSPEED"),
        panels=("MD Analysis", "Geometry Trace")),
    "water": dict(
        code="ECCE-MD", deck=".mdin", program="ecce-md", polls=300,
        builder=["wait 4000", "smiles O", "wait 1500", "info", "expect atoms 3", "save", "wait 4000", "quit"],
        calced=["wait 3000", "ready", "info", "wait 1000", "button save", "wait 5000", "info", "notes", "shot editor", "quit"],
        props=("TEMPVEC", "PRESSVEC", "GEOMTRACE", "MDSPEED"),
        panels=("MD Analysis", "Geometry Trace")),
    "si-bands": dict(
        code="ECCE-PW", deck=".epwin", program="ecce-pw",
        builder=["wait 4000", "add Si Lone 0 0 0", "add Si Lone 1.920 1.109 0.784", "wait 1500",
                 "panel Periodic Builder", "wait 2000", "pbc create", "wait 1000", "pbc type Lattice",
                 "pbc cell 3.84 3.84 3.84 60 60 60", "wait 1500",
                 "info", "expect atoms 2", "save", "wait 4000", "quit"],
        calced=["wait 3000", "ready", "info", "details theory", "wait 3000", "shot theory", "close-details",
                "gui ES.Runtype.ECCEPW.Bands 1", "wait 1000",
                "details runtype", "wait 3000", "shot runtype", "close-details", "wait 1000",
                "button save", "wait 5000", "info", "notes", "shot editor", "quit"],
        props=("TE", "BANDS", "BANDGAP"),
        panels=("Band Structure",)),
}


def check(ok, what, detail=""):
    if ok:
        qe.ok(what)
    else:
        qe.fail("%s %s" % (what, str(detail)[:400]))
    return ok


def deckOf(name, ending):
    for folder, _, files in os.walk(qe.calcRoot("first", name)):
        for f in files:
            if f.endswith(ending):
                return open(os.path.join(folder, f), errors="replace").read()
    return ""


def walk(display, tmp, outdir, org, name):
    case = CASES[name]
    url = "%s/first/%s" % (qe.userUrl(), name)
    answer = org.send("newcalc first %s %s" % (name, case["code"]))
    if not check(answer.startswith("ok"), name + ": New Calculation", answer):
        return
    shots = qe.Shots(display, outdir, tmp)

    def app(wrapper, hook, script, size, names, env=None, title="ECCE"):
        status, log = qe.runApp(display, shots, wrapper, ("-context", url), dict(env or {}, _HOOK=hook),
                                script, size, names, title=title,
                                sizeDelay=20 if hook == "ECCE_VIEWER_SCENE" else 0)
        for line in log.splitlines():
            if re.search(r"SCRIPT: .*(FAIL|unknown|no |exception)", line):
                qe.fail("%s: %s" % (wrapper, line.strip()))
            elif re.search(r"BUILDER:|CALCED: |LAUNCHER\]", line):
                qe.say("   " + line.strip()[:300])
        return log

    app("ecce-builder", "ECCE_BUILDER_SCRIPT", case["builder"], (1366, 768), {})
    log = app("ecce-calced", "ECCE_CALCED_SCRIPT", case["calced"], (1100, 760),
              {"theory": ("Editor", name + "-1-theory.png"), "runtype": ("Editor", name + "-2-runtype.png"),
               "editor": name + "-3-editor.png"})
    infos = re.findall(r"CALCED: theory=.* launch=(\w+)", log)
    check(infos and infos[-1] == "enabled", name + ": Launch is enabled", infos)
    deck = deckOf(name, case["deck"])
    check(deck, name + ": the input is written")
    if name == "si-bands":
        check("face-centred cubic" in deck, name + ": the path is that of the face-centred cubic lattice")
    qe.say(deck[:1500])
    #  No machine and no path was registered.
    app("ecce-launcher", "ECCE_LAUNCHER_SCRIPT",
        ["wait 3000", "machine localhost", "rundir " + os.path.join(fixture.stateHome(), "runs", name), "wait 1500",
         "shot %s/%s-4-launcher.png" % (outdir, name), "launch", "wait 20000", "quit"], (700, 700), {}, title=None)
    joblog = os.path.join(qe.calcRoot("first", name), "Outputs", "eccejobstorelog.ecce_run_log")
    text = open(joblog, errors="replace").read() if os.path.exists(joblog) else ""
    if not check("script generation failed" not in text, name + ": Launch writes the job script", text[-400:]):
        return
    state = ""
    for _ in range(case.get("polls", 100)):
        state = org.send("state " + url)
        if re.search("(?i)complete|loaded|fail|unsuccess|kill", state):
            break
        time.sleep(3)
    check(re.search("(?i)complete|loaded", state), name + ": the run is complete", state)
    time.sleep(5)
    for key in case["props"]:
        check(qe.propFile("first", name, key), "%s: %s is stored" % (name, key))
    qe.say("summary: " + org.send("summary " + url))
    for panel in case["panels"]:
        app("ecce-builder", "ECCE_VIEWER_SCENE", ["hold 25", "viewall", "snap results-ready", "hold 60"], (1366, 768),
            {"results-ready.ppm": "%s-5-%s.png" % (name, panel.lower().replace(" ", "-"))},
            env={"ECCE_OPEN_PANEL": panel, "ECCE_VIEWER_SCENE_OUT": "@", "ECCE_VIEWER_SCENE_SIZE": "640x480",
                 "ECCE_VIEWER_SCENE_HOLD": "70"})
    org.send("snap " + os.path.join(outdir, name + "-6-organizer.png"))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--case", action="append", choices=sorted(CASES))
    options, rest = parser.parse_known_args()
    names = [n for n in options.case or sorted(CASES) if
             os.path.isdir(os.path.join(apps.INSTALL, "data/client/packs", CASES[n]["code"]))]
    if not names:
        qe.say("SKIP: this install offers neither ECCE-MD nor ECCE-PW")
        return 77
    folder = tempfile.mkdtemp(prefix="builtin-walk-")
    qe.LOCAL.append(os.path.join(folder, "data"))
    os.makedirs(qe.LOCAL[0])
    os.environ["ECCE_LOCAL_DATA"] = qe.LOCAL[0]

    def checkApp(display, name, results, verbose=False):
        outdir = os.environ.get("BUILTIN_WALK_PNGS") or os.path.join(folder, "png")
        os.makedirs(outdir, exist_ok=True)
        #  As `ecce` does at a first start.
        shutil.copy(os.path.join(apps.INSTALL, "siteconfig", "CONFIG-Examples", "CONFIG.localhost"),
                    os.path.join(fixture.stateHome(), ".ECCE", "CONFIG.localhost"))
        org = qe.Organizer(display, folder, ())
        try:
            time.sleep(15)
            qe.say(org.send("newproject first"))
            for case in names:
                walk(display, folder, outdir, org, case)
        finally:
            org.stop()
        if qe.failures:
            results.fail("builtin-walkthrough", "; ".join(qe.failures))

    xdisplay.SCREEN = "1700x1450x24"
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + rest
    status = run_tests.main()
    shutil.rmtree(folder, ignore_errors=True)
    return status


if __name__ == "__main__":
    sys.exit(main())
