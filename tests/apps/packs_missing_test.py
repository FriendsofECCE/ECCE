#!/usr/bin/env python3
"""An old Gaussian-09 (and MOPAC, LAMMPS) calculation without its code pack (#475), headless.

Needs an install built with ECCE_CODE_PACKS=ON: that install leaves G09's
files out (packs/G09/pack.txt) and carries the read-side stand-in
data/client/config/missing-packs/Gaussian-09.edml.  A stored calculation
(a Gaussian-16 example relabelled Gaussian-09) must then, with no pack:
list and show its summary, report the pack it needs, open the editor
read-only with that message, and open the Viewer; all without a crash.
With the pack installed from the zip the tree builds, the same calculation
needs nothing; Gaussian-09, retired, is not offered for new calculations.

Same isolation as run_tests.py.  Exit 77 (skip) without an install or Xvfb.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "tools", "packs"))

import apps        # noqa: E402
import run_tests   # noqa: E402
import build_pack  # noqa: E402

NS = "http://www.emsl.pnl.gov/ecce:"
STORED = os.path.join(ROOT, "data/client/examples/workflows/sn2-cl-ch3br/"
                            "g16-reactant/stored/sn2_reactant")
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data", "project.ecce-meta")
SPEC = build_pack.read_spec(os.path.join(ROOT, "packs", "G09", "pack.txt"))
MOPAC_SPEC = build_pack.read_spec(os.path.join(ROOT, "packs", "MOPAC", "pack.txt"))
LAMMPS_SPEC = build_pack.read_spec(os.path.join(ROOT, "packs", "LAMMPS", "pack.txt"))
MOPAC_STORED = os.path.join(ROOT, "data/client/examples/getting-started/mopac-ammonia/"
                                  "stored/ammonia")
failures = []


def check(ok, what, detail=""):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            print("      " + str(detail)[-1500:].replace("\n", "\n      "))
    return ok


def answer(log, command):
    tag = "ECCE_TEST_ORGANIZER: %s: " % command
    hits = [l.split(tag, 1)[1] for l in log.splitlines() if tag in l]
    return hits[-1] if hits else None


def makeCalc(project):
    calc = os.path.join(project, "g09_reactant")
    shutil.copytree(STORED, calc, symlinks=True)
    meta = os.path.join(calc, ".ecce-meta")
    lines = [".\t%sapplication\t\tGaussian-09" % NS
             if l.startswith(".\t%sapplication\t" % NS) else l
             for l in open(meta).read().splitlines()]
    with open(meta, "w") as handle:
        handle.write("\n".join(lines) + "\n")
    return calc


def makeMopacCalc(project):
    calc = os.path.join(project, "mopac_ammonia")
    shutil.copytree(MOPAC_STORED, calc, symlinks=True)
    return calc


def makeLammpsCalc(project):
    """A stored calculation relabelled LAMMPS, a code that exists only as a pack."""
    calc = os.path.join(project, "lammps_run")
    shutil.copytree(MOPAC_STORED, calc, symlinks=True)
    meta = os.path.join(calc, ".ecce-meta")
    text = open(meta).read()
    with open(meta, "w") as handle:
        handle.write(text.replace("application\t\tMOPAC", "application\t\tLAMMPS"))
    return calc


def organizer(display, work, data, packdirs, commands, editor=None):
    cmds = os.path.join(work, "commands")
    # Unasked New offers only ECCE's own programs; with every code ticked
    # `packs codes` says which codes the packs in use bring.
    with open(cmds, "w") as handle:
        handle.write("\n".join(["prefs codes all"] + commands) + "\n")
    answered = apps.organizer_done(cmds)
    since = []

    def ready():
        # The editor is a program of its own: its message, or 25 s in which
        # it could have written one.
        if not since and answered():
            since.append(time.time())
        return bool(since) and (time.time() - since[0] > 25 or
                                editor is not None and apps.log_has(editor)())

    result = apps.run(display, "organizer", windowTimeout=120, settle=240, ready=ready,
                      env={"ECCE_TEST_ORGANIZER": cmds, "ECCE_LOCAL_DATA": data,
                           "ECCE_PACK_DIRS": packdirs, "ECCE_PACK_NO_NETWORK": "1"})
    return result, result.log or ""


def helpPage(display, work, data, packdirs):
    """The pack's help page is in the Help window's contents, and its link to
    one of ECCE's own pages opens that page."""
    png = os.path.join(work, "help.png")
    result = apps.run(display, "organizer", windowTimeout=120, settle=180,
                      ready=apps.log_has("ECCE_TEST_HELP: organizer: link "),
                      env={"ECCE_TEST_HELP": png, "ECCE_LOCAL_DATA": data, "ECCE_PACK_DIRS": packdirs,
                           "ECCE_TEST_HELP_CONTENTS": "LAMMPS: classical molecular dynamics and minimisation",
                           "ECCE_TEST_HELP_LINK": "machines.html"})
    log = result.log or ""
    check("contents " in log and " lammps.html" in log and "contents -1" not in log,
          "pack installed: its help page is in the Help window", log[-1500:])
    check("ECCE_TEST_HELP: organizer: link machines.html" in log,
          "pack installed: the page's link opens ECCE's own page", log[-1500:])


def run(display):
    inst = apps.INSTALL
    check(not os.path.exists(os.path.join(inst, "data/client/cap/Gaussian-09.edml")) and
          not os.path.exists(os.path.join(inst, "scripts/parsers/ai.gauss09")),
          "the flag-ON install leaves G09's files out")
    check(os.path.isfile(os.path.join(inst, "data/client/config/missing-packs/Gaussian-09.edml")),
          "the install carries the Gaussian-09 stand-in")
    check(not os.path.exists(os.path.join(inst, "data/client/cap/MOPAC.edml")) and
          not os.path.exists(os.path.join(inst, "scripts/parsers/ai.mopac")) and
          'applicationType="MOPAC"' not in
          open(os.path.join(inst, "data/client/config/ResourceDescriptorRxn.xml"),
               encoding="latin-1").read(),
          "the flag-ON install leaves MOPAC's files and registration out")
    check(os.path.isfile(os.path.join(inst, "data/client/config/missing-packs/MOPAC.edml")),
          "the install carries the MOPAC stand-in")
    check(not os.path.exists(os.path.join(inst, "data/client/cap/LAMMPS.edml")) and
          os.path.isfile(os.path.join(inst, "data/client/config/missing-packs/LAMMPS.edml")),
          "the install has the LAMMPS stand-in and not its files")

    work = tempfile.mkdtemp(prefix="ecce-packsmissing-")
    data = tempfile.mkdtemp(prefix="ecce-packsmissing-data-")
    try:
        user, system = os.path.join(work, "user"), os.path.join(work, "system")
        os.makedirs(user)
        os.makedirs(system)
        # The third folder stands for the packs that come with ECCE: without
        # it MOPAC and LAMMPS would never be missing.
        none = os.path.join(work, "none")
        os.makedirs(none)
        dirs = os.pathsep.join((user, system, none))
        project = os.path.join(data, "users", "local", "packs-test")
        os.makedirs(project)
        shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
        url = "file://" + makeCalc(project)
        murl = "file://" + makeMopacCalc(project)
        lurl = "file://" + makeLammpsCalc(project)

        result, log = organizer(display, work, data, user + os.pathsep + system, [
            "packs codes", "packs missing " + url, "packs missing " + murl,
            "packs missing " + lurl, "probe"])
        codes = (answer(log, "packs codes") or "").split(",")
        check("MOPAC" in codes and "LAMMPS" in codes and "Gaussian-09" not in codes and
              all(answer(log, "packs missing " + u) == "none" for u in (url, murl, lurl)),
              "nothing installed by the user: the three come with ECCE, Gaussian-09 is not offered", log[-2000:])

        result, log = organizer(display, work, data, dirs, [
            "packs codes", "packs missing " + url, "summary " + url,
            "start CalculationEditor " + url, "start CalculationViewer " + url,
            "packs missing " + murl, "summary " + murl,
            "packs missing " + lurl, "summary " + lurl, "start CalculationEditor " + lurl, "probe"],
            editor="CALCED: read-only, missing pack LAMMPS")
        check(not result.crashed, "no pack: the Organizer, editor and Viewer ran",
              "CRASHED (%s)\n%s" % (result.signalName, log[-3000:]) if result.crashed else "")
        codes = (answer(log, "packs codes") or "").split(",")
        check("Gaussian-09" not in codes and "MOPAC" not in codes and "ECCE-QM" in codes,
              "no pack: Gaussian-09 and MOPAC are not offered", log[-2000:])
        missing = answer(log, "packs missing " + murl) or ""
        check(missing.startswith("MOPAC | ") and "(MOPAC-<version>.zip)" in missing,
              "no pack: the MOPAC calculation names its pack", missing or log[-2000:])
        summary = answer(log, "summary " + murl) or ""
        check(summary.startswith("ok") and "Formula=<none>" not in summary,
              "no pack: the MOPAC summary shows the stored calculation", summary or log[-2000:])
        missing = answer(log, "packs missing " + lurl) or ""
        check("LAMMPS" not in codes and missing.startswith("LAMMPS | ") and
              "(LAMMPS-<version>.zip)" in missing,
              "no pack: LAMMPS is not offered and its calculation names the pack", missing or log[-2000:])
        summary = answer(log, "summary " + lurl) or ""
        check(summary.startswith("ok") and "Formula=<none>" not in summary,
              "no pack: the LAMMPS summary shows the stored calculation", summary or log[-2000:])
        check("CALCED: read-only, missing pack LAMMPS" in log,
              "no pack: the LAMMPS calculation opens read-only with the message", log[-2000:])
        missing = answer(log, "packs missing " + url) or ""
        check(missing.startswith("G09 | ") and "(G09-<version>.zip)" in missing,
              "no pack: the calculation names the pack to install", missing or log[-2000:])
        summary = answer(log, "summary " + url) or ""
        check(summary.startswith("ok") and "Formula=<none>" not in summary,
              "no pack: the summary shows the stored calculation", summary or log[-2000:])
        check("CALCED: read-only, missing pack G09" in log,
              "no pack: the editor opens read-only with the message", log[-2000:])
        check(answer(log, "probe") is not None, "no pack: the Organizer still answers", log[-2000:])

        for spec in (SPEC, MOPAC_SPEC, LAMMPS_SPEC):
            zpath = build_pack.build(spec, os.path.join(work, "zip"))
            proc = subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "ecce-pack"),
                                   "install", str(zpath)],
                                  env=dict(os.environ, ECCE_PACK_DIRS=dirs, ECCE_HOME=inst,
                                           ECCE_PACK_NO_NETWORK="1"),
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  universal_newlines=True)
            check(proc.returncode == 0, "the %s pack installs" % spec["pack"], proc.stdout)
        result, log = organizer(display, work, data, dirs, [
            "packs codes", "packs missing " + url, "start CalculationEditor " + url,
            "packs missing " + murl, "packs missing " + lurl, "probe"])
        check(not result.crashed, "pack installed: the Organizer and editor ran",
              "CRASHED (%s)\n%s" % (result.signalName, log[-3000:]) if result.crashed else "")
        check("Gaussian-09" not in (answer(log, "packs codes") or "").split(","),
              "pack installed: Gaussian-09, retired, is not offered", log[-2000:])
        check(answer(log, "packs missing " + url) == "none",
              "pack installed: the calculation needs no pack", log[-2000:])
        check("MOPAC" in (answer(log, "packs codes") or "").split(",") and
              answer(log, "packs missing " + murl) == "none",
              "pack installed: MOPAC is offered and its calculation needs no pack", log[-2000:])
        check("LAMMPS" in (answer(log, "packs codes") or "").split(",") and
              answer(log, "packs missing " + lurl) == "none",
              "pack installed: LAMMPS is offered and its calculation needs no pack", log[-2000:])
        check("CALCED: read-only, missing pack" not in log,
              "pack installed: the editor is not held read-only for a pack", log[-2000:])
        helpPage(display, work, data, dirs)
    finally:
        shutil.rmtree(work, ignore_errors=True)
        shutil.rmtree(data, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("packs-missing", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
