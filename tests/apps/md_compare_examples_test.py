#!/usr/bin/env python3
"""Compare between the General Chemistry gas runs, in the tree as imported.

File > Open Example Calculations puts each GROMACS run in a study inside its
topic (Examples/General_Chemistry/Gases,_liquids_and_solids/ar-gas-300K/dynamics),
so Compare must look inside studies: from he-gas it offers ar-gas and the
other way round.  With ECCE_MDCOMPARE_PNG=<dir> the argon, water and NaCl
runs are photographed (atoms drawn, molecules whole across the cell).

    ECCE_TEST_HOME=<install> ECCE_TEST_WRAPPERS=<wrappers> \\
        tests/apps/md_compare_examples_test.py

Exit status 77 (skip) without an installed organizer or Xvfb.
"""

import csv
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps  # noqa: E402
import isolate  # noqa: E402
import xdisplay  # noqa: E402

SKIP = 77
TOPIC = os.path.join("Examples", "General_Chemistry", "Gases,_liquids_and_solids")
bad = 0


def check(ok, what, detail=""):
    global bad
    print("%s  %s%s" % ("ok  " if ok else "FAIL", what,
                        ("  (" + detail + ")") if detail and not ok else ""))
    if not ok:
        bad += 1


def check_that(ok, what):
    check(ok, what)
    return ok


def task(root, study):
    found = glob.glob(os.path.join(root, TOPIC, study, "*", ".ecce-meta"))
    return os.path.dirname(found[0]) if found else None


def example(root, name):
    """A calculation of the topic that is in no study."""
    found = glob.glob(os.path.join(root, TOPIC, "**", name, ".ecce-meta"), recursive=True)
    return os.path.dirname(found[0]) if found else None


def builder(display, url, lines, png=None, windowTimeout=90, settle=30,
            panel="Speed Distribution"):
    script = tempfile.mktemp(prefix="bscript-")
    with open(script, "w") as f:
        f.write("\n".join(lines) + "\nquit\n")
    env = {"ECCE_BUILDER_SCRIPT": script, "ECCE_PANEL_MODE": "detail",
           "ECCE_OPEN_PANEL": panel}
    result = apps.run(display, "builder", args=["-context", url],
                      windowTimeout=windowTimeout, settle=settle, env=env,
                      inspect=(lambda d: subprocess.run(
                          ["import", "-window", "root", png],
                          env=d.env(), timeout=60)) if png else None)
    builder.window = result.secondsToWindow
    return result.log or ""


def run(display, data, work):
    root = os.path.join(data, "users", "local")
    script = os.path.join(work, "commands")
    with open(script, "w") as f:
        f.write("examples genchem\n")
    holder = {}

    def imported(_display):
        end = time.time() + 900
        while time.time() < end:
            # The organizer is stopped when this returns, so wait for the
            # big trajectories too: an import cut short leaves no structure.
            done = [task(root, st) for st in ("ar-gas-300K", "he-gas", "water-spce",
                                              "nacl-dissolving", "ar-gas-40K",
                                              "ar-gas-100K", "ar-gas-130K", "ar-gas-200K")]
            done += [example(root, "argon_liquid")]
            if all(done) and all(os.path.exists(os.path.join(d, "Props", "GEOMTRACE"))
                                 for d in done):
                time.sleep(20)
                break
            time.sleep(5)
        holder["done"] = True

    result = apps.run(display, "organizer", windowTimeout=60, settle=10,
                      env={"ECCE_TEST_ORGANIZER": script,
                           "ECCE_NO_EXAMPLE_IMPORT": ""}, inspect=imported)
    ar, he = task(root, "ar-gas-300K"), task(root, "he-gas")
    check(ar and he, "the gas runs were imported as studies under the topic",
          "%s / %s" % (ar, he))
    if not (ar and he):
        print((result.log or "")[-2000:])
        return
    for own, other in ((he, "ar-gas-300K"), (ar, "he-gas")):
        log = builder(display, "file://" + own + "/", ["wait 6000",
                                                        "mdcompare speed ?"])
        m = re.search(r"BUILDER: mdcompare candidates=(\d+) ms=(\d+) (.*)$", log, re.M)
        offered = m.group(3).split("|") if m else []
        check(m and int(m.group(2)) < 2000,
              "Compare's search takes under 2 s (only the run's topic)",
              m.group(0) if m else "")
        check(any(("/%s/" % other) in o or o.startswith(other + "/")
                  for o in offered),
              "Compare from %s offers %s" % (os.path.basename(os.path.dirname(own)), other),
              m.group(0) if m else log[-1500:])
    # The examples hold no trajectory file: MD Analysis reads the stored frames (#1183).
    for what, own in (("ECCE-MD", example(root, "argon_liquid")), ("GROMACS", task(root, "ar-liquid"))):
        if not check_that(own, what + ": liquid argon was imported"):
            continue
        dump = os.path.join(work, what + "-rdf.txt")
        log = builder(display, "file://" + own + "/",
                      ["wait 4000", "gmxa wait", "gmxa state", "gmxa analysis rdf", "gmxa run",
                       "gmxa dump " + dump, "gmxa state"], panel="MD Analysis")
        states = [l for l in log.splitlines() if l.startswith("BUILDER: gmxa ")]
        check(states and "stored frames" in states[0] and "element:Ar" in states[0],
              what + ": the panel lists the groups and says what it reads", str(states[:1]) + log[-800:])
        m = re.search(r"first peak height g\(r\)\D*([\d.]+)", states[-1]) if states else None
        check(m and 2.4 < float(m.group(1)) < 3.4 and "curves=0" not in states[-1],
              what + ": g(r) of liquid argon is drawn", str(states[-1:]))
    studies = ("ar-gas-40K", "ar-gas-100K", "ar-gas-130K", "ar-gas-200K")
    runs = [task(root, study) for study in studies]
    check(all(runs), "all four argon temperatures were imported")
    if all(runs):
        # Study-qualified names distinguish tasks that are all named dynamics.
        names = [study + "/" + os.path.basename(run)
                 for study, run in zip(studies[1:], runs[1:])]
        for kind in ("speed", "msd"):
            path = os.path.join(work, kind + "-four.csv")
            compare = "comparewith" if kind == "speed" else "comparewith msd"
            commands = ["wait 6000", "%s %s" % (compare, " ".join(reversed(names))),
                        "mdcsv %s %s" % (kind, path),
                        "mdcompare %s %s" % (kind, names[0]),
                        "mdcompare %s none" % kind]
            log = builder(display, "file://" + runs[0] + "/", commands,
                          panel="Speed Distribution" if kind == "speed" else "Displacement (MSD)")
            check("mdcsv curves=8 ok" in log and
                  "mdcompare %s curves=8 ok" % names[-1] in log,
                  "%s: three compared argon runs plus the current run are drawn" % kind,
                  log[-2000:])
            check("mdcompare %s curves=4 ok" % names[0] in log and
                  "mdcompare none curves=2 ok" in log,
                  "%s: replacing the set and removing all comparisons redraws it" % kind,
                  log[-2000:])
            if os.path.exists(path):
                with open(path) as f:
                    rows = list(csv.reader(line for line in f if not line.startswith("#")))
                suffix = "_measured" if kind == "speed" else "_msd_nm2"
                atom = "Ar" if kind == "speed" else "AR"
                labels = [atom + "_" + name + suffix for name in names]
                header = rows[0] if rows else []
                check(all(label in header for label in labels) and
                      header.index(labels[0]) < header.index(labels[1]) < header.index(labels[2]) and
                      len(header) == (12 if kind == "speed" else 8) and
                      all(len(row) == len(header) for row in rows),
                      "%s: all three compared runs reach CSV columns in folder order" % kind,
                      repr(header))
            else:
                check(False, "%s: comparison CSV exists" % kind)
    shots = os.environ.get("ECCE_MDCOMPARE_PNG")
    if shots:
        os.makedirs(shots, exist_ok=True)
    only = os.environ.get("ECCE_MDCOMPARE_ONLY")
    for study in ("ar-gas-300K", "water-spce", "nacl-dissolving"):
        if only and study != only:
            continue
        own = task(root, study)
        if not own:
            continue
        png = os.path.join(shots, study + ".png") if shots else None
        # Loading a trajectory can be slow, so the queries wait for it.
        wait = 150000 if study == "nacl-dissolving" else 60000
        t0 = time.time()
        log = builder(display, "file://" + own + "/",
                      ["background 1 1 1"] + ["stamp", "info", "wait 1000"] * (wait // 4000)
                      + ["drawn", "bondlen", "viewall", "wait 20000"], png,
                      windowTimeout=900, settle=wait // 1000 + 40)
        print("%s: window after %s s, %.0f s in all%s"
              % (study, builder.window, time.time() - t0,
                 ("; picture " + png) if png else ""))
        events = re.findall(r"BUILDER: (?:stamp ([\d.]+)|atoms=(-?\d+))", log)
        seen, stamp = [], None
        for st, at in events:
            if st:
                stamp = float(st)
            else:
                seen.append((stamp, int(at)))
        atoms = seen[-1][1] if seen else -1
        ready = next((st for st, a in seen if a > 0), None)
        print("%s: structure on screen %s s after launch"
              % (study, "never" if ready is None else "%.1f" % (ready - t0)))
        check(ready is not None and ready - t0 < 60,
              "%s: its structure is on screen within a minute" % study)
        m = re.search(r"BUILDER: drawn(.*) total=(\d+) of (\d+)", log)
        drawn = dict(kv.split("=") for kv in m.group(1).split()) if m else {}
        check(atoms > 0 and m and int(m.group(2)) == atoms,
              "%s: every one of its %d atoms is drawn" % (study, atoms),
              (m.group(0) if m else "") + log[-2500:])
        if study == "ar-gas-300K":
            check(drawn.get("Ar") == "1000", "ar-gas: 1000 Ar drawn", str(drawn))
        if study == "water-spce":
            m = re.search(r"BUILDER: bondlen bonds=(\d+) longest=([\d.]+) "
                          r"longer_than_2.5=(\d+)", log)
            check(m and int(m.group(1)) > 1900 and int(m.group(3)) == 0,
                  "water-spce: its molecules are whole, no bond across the cell",
                  m.group(0) if m else log[-1500:])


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
    work = tempfile.mkdtemp(prefix="mdcompare-",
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
    if not os.environ.get("ECCE_TEST_KEEP"):
        shutil.rmtree(work, ignore_errors=True)
    print("PASSED" if bad == 0 else "FAILED %d" % bad)
    return 0 if bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
