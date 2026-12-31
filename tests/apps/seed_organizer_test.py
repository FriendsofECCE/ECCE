#!/usr/bin/env python3
"""Seeds in the Organizer (#953), headless, through its hooks.

Edit > Preferences > General > Seed: a wrong check character is refused with
a message; the Lab 1 seed (0001-2) shows its name at once, leaves only
ECCE-QM among the codes of File > New (without "To activate more codes")
and hides Allocations from the Tools menu, while a calculation of a hidden
code still opens; Show everything brings all back; a configuration file
carrying "seed" applies it; a teacher's Z seed file in ~/.ECCE/seeds is
found; Tools > Seed Editor saves a Z seed and opens it again.

Same isolation as code_choice_test.py.  Exit 77 (skip) without an install
or Xvfb.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
FIX = os.path.join(HERE, "fixtures")
PROJECT_META = os.path.join(HERE, "..", "..", "tools", "screenshots", "data",
                            "project.ecce-meta")
failures = []


def check(ok, what, detail=""):
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        print("      | " + str(detail)[-400:])
    return ok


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
    import seed   # tools/seed.py: the ids are computed, not copied
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    os.environ.pop("DISPLAY", None)
    os.environ.pop("ECCE_SEED", None)
    home = os.environ.get("ECCE_REALUSERHOME")
    work = tempfile.mkdtemp(prefix="seed-", dir=home)
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    shutil.copytree(os.path.join(FIX, "calc-water-opt"), os.path.join(project, "nw"),
                    symlinks=True)
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_TEST_ORGANIZER_NOLAUNCH"] = "1"
    seeds = os.path.join(home, ".ECCE", "seeds")
    shutil.rmtree(seeds, ignore_errors=True)
    os.makedirs(seeds)
    teacher = seed.make_id("Z00A")
    open(os.path.join(seeds, "teacher.seed"), "w").write(
        "seed %s\n  name Teacher's lab\n  show ecceqm\n" % teacher)
    saved = seed.make_id("Z001")       # the first free local id
    profile = os.path.join(work, "course.json")
    json.dump({"format": "ecce-configuration", "version": 4, "revision": 4,
               "dataServers": [], "computeResources": [], "jobCreationCodes": [],
               "seed": "0001-2"}, open(profile, "w"))
    nw = "file://" + os.path.join(project, "nw")
    steps = [
        "prefs codes all",
        "prefs seed clear",
        "filemenu",                                   # 2
        "toolsmenu " + nw,
        "prefs seed type 0001-3",                     # 4
        "prefs seed type ooo1-2",
        "filemenu",                                   # 6
        "toolsmenu " + nw,
        "select " + nw,
        "toolsclick Electronic Structure Editor...",  # 9
        "prefs seed clear",
        "filemenu",                                   # 11
        "toolsmenu " + nw,
        "prefs seed profile " + profile,              # 13
        "prefs seed type " + teacher.lower(),
        "seededitor name Test lab",                   # 15
        "seededitor tick ecceqm on",
        "seededitor tick orbitals on",
        "seededitor save",                            # 18
        "seededitor name changed",
        "seededitor open " + saved,                   # 20
        "prefs seed type " + saved,
        "prefs seed clear",                           # 22
    ]
    cmds = os.path.join(work, "commands")
    open(cmds, "w").write("".join(s + "\n" for s in steps))
    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            # 23 steps outlast a fixed settle on a busy host: wait for the last.
            result = apps.run(display, "organizer", windowTimeout=60, settle=300,
                              ready=apps.organizer_done(cmds),
                              env={"ECCE_TEST_ORGANIZER": cmds})
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    log = result.log or ""
    seq = [l.split("ECCE_TEST_ORGANIZER: ", 1)[1] for l in log.splitlines()
           if "ECCE_TEST_ORGANIZER: " in l]
    # Other hook lines (toolsclick's "startApp ...") come between the answers:
    # pair each step with the next answer that names it; a step without one
    # does not swallow the answers of the steps after it.
    a = {}
    at = 0
    for number, line in enumerate(steps):
        a[number] = ""
        for k in range(at, len(seq)):
            if seq[k].startswith(line + ": "):
                a[number], at = seq[k][len(line) + 2:], k + 1
                break
    answered = sum(1 for v in a.values() if v)
    print("%d of %d steps answered (%d hook lines)" % (answered, len(steps), len(seq)))
    for number, line in enumerate(steps):
        print("  %2d %s -> %s" % (number, line, a[number][:300]))
    check(not result.crashed, "the Organizer did not crash", log)
    codes = ("ORCA", "NWChem", "MOPAC", "xTB", "Psi4", "GROMACS")
    check(any("new=" + c in a[2] for c in codes) and "new=ECCE-QM" in a[2],
          "no seed: File > New has ECCE-QM and other codes", a[2])
    check("Allocations" in a[3] and "Seed Editor" in a[3],
          "no seed: Tools has Allocations and Seed Editor", a[3])
    check("wrong or two are swapped" in a[4] and a[4].startswith("seed= "),
          "a wrong check character: a message, no seed", a[4])
    check(a[5].startswith("seed=0001-2 label=Lab 1: Diatomic molecules"),
          "0001-2 typed as ooo1-2: the seed's name at once", a[5])
    check("new=ECCE-QM" in a[6] and not any("new=" + c in a[6] for c in codes) and
          "To activate more codes" not in a[6],
          "Lab 1: File > New has ECCE-QM and no other code", a[6])
    check("Allocations" not in a[7] and "Seed Editor" in a[7],
          "Lab 1: Tools has no Allocations (remote machines hidden)", a[7])
    check("startApp CalculationEditor force=0 url=" + nw in log,
          "Lab 1: the NWChem calculation still opens in the Calculation Editor",
          a[9] + " | " + log[-300:])
    check(a[10].startswith("seed= label=No seed") and a[10].endswith("clear=0"),
          "Show everything clears the seed", a[10])
    check(any("new=" + c in a[11] for c in codes) and "Allocations" in a[12],
          "after Show everything: the codes and Allocations are back", a[11] + a[12])
    check(a[13].startswith("seed=0001-2 label=Lab 1"),
          "a configuration file with \"seed\" applies it", a[13])
    check(a[14].startswith("seed=%s label=Teacher's lab" % teacher),
          "a teacher's Z seed file in ~/.ECCE/seeds is found", a[14])
    check(a[18].startswith("id=%s name=[Test lab] shown=ecceqm,orbitals" % saved) and
          "Hidden: ORCA" in a[18], "Seed Editor: Save gives a Z id, the preview lists hidden groups", a[18])
    check(os.path.exists(os.path.join(seeds, saved.replace("-", "") + ".seed")),
          "Seed Editor: the seed is a file in ~/.ECCE/seeds", os.listdir(seeds))
    check(a[20].startswith("id=%s name=[Test lab] shown=ecceqm,orbitals " % saved),
          "Seed Editor: Open shows what the saved seed does", a[20])
    check(a[21].startswith("seed=%s label=Test lab" % saved),
          "the saved seed works in Preferences", a[21])
    shutil.rmtree(seeds, ignore_errors=True)
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
