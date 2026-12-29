#!/usr/bin/env python3
"""Opening an example set whose project exists adds what is missing (#571).

    tests/apps/examples_topup_test.py        own Xvfb, services, local data

Examples/Organic_Chemistry is made as an earlier version left it: the topic
Bonding in hydrocarbons with ethane only, a calculation of the user's own
beside it, and the marker of an older exampleSet; ethene as an older
copy (another stamp, a property missing) is replaced, ethyne with an annotation
of the user's is kept (#1434), and so are a rerun example and one
without ECCE's stamp that the user changed (#569); a kept one gains only
ECCE's exampleKept.  1. "examples organic"
(File > Open Example Calculations) adds the other topics and calculations
and leaves ethane and the user's calculation alone.  2. The first start
after an upgrade (older Organizer.ExampleSet preference) restores a
calculation removed afterwards, again without touching the rest.  3. A set
marked unfinished is finished at the next start, and what was being parsed is
made anew.  4. In a finished set a deleted calculation stays away.

Same installed tree and isolation as run_tests.py.  Exit 77 (skip) without
an install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402
import examples_test as ex   # noqa: E402
from examples_preparsed_test import VOLATILE   # noqa: E402

SKIP = 77
EXAMPLES = os.path.join(ROOT, "data", "client", "examples")
META = ".\thttp://www.emsl.pnl.gov/ecce:%s\t\t%s\n"
PROJECT = "Examples/Organic_Chemistry"
RERUN, OWN = "dichlorobutane_rr", "dichlorobutane_ss"   # in Chirality


def exampleSetVersion():
    src = open(os.path.join(ROOT, "src", "apps", "organizer", "CalcMgr.C")).read()
    return re.search(r'kExampleSetVersion = "(\d+)"', src).group(1)


def folder(path, mark=None):
    os.makedirs(path)
    with open(os.path.join(path, ".ecce-meta"), "w") as f:
        f.write(META % ("contenttype", "ecceProject"))
        if mark:
            f.write(META % ("exampleSet", mark))


def snapshot(calcDir):
    """{relative file: (mtime_ns, size)} of one calculation folder; its own
    sidecar by its sorted lines without exampleKept, which a kept copy
    gains (FileEDSI writes the sidecar anew, sorted).  Without the empty
    .ecce-meta.lock that write leaves: FileEDSI's flock file, which the
    top-up itself does not count as the user's (hiddenFiles)."""
    out = {}
    for base, _dirs, files in os.walk(calcDir):
        for name in files:
            if name == ".ecce-meta.lock":
                continue
            path = os.path.join(base, name)
            rel = os.path.relpath(path, calcDir)
            if rel == ".ecce-meta":
                out[rel] = sorted(l for l in open(path, errors="replace")
                                  if ":exampleKept\t" not in l)
                continue
            st = os.stat(path)
            out[rel] = (st.st_mtime_ns, st.st_size)
    return out


def asCopied(calcDir, *extra):
    """The sidecar as an import leaves it: no launch data, then the extra lines.
    An extra line replaces the shipped one of its key (an annotation): two
    lines of one key are one property, and the next write keeps only one."""
    path = os.path.join(calcDir, ".ecce-meta")
    drop = VOLATILE | {e[0] for e in extra}
    lines = [l for l in open(path, errors="replace")
             if l.split("\t")[1].rsplit(":", 1)[-1] not in drop]
    with open(path, "w") as f:
        f.writelines(lines + [META % e for e in extra])


def mark(root):
    text = open(os.path.join(root, PROJECT, ".ecce-meta"),
                errors="replace").read()
    found = re.findall(r"exampleSet\t\t(\S+)", text)
    return found[-1] if found else None


def run(display, data, work, problems):
    root = os.path.join(data, "users", "local")
    project = os.path.join(root, PROJECT)
    top = os.path.join(root, "Examples")
    folder(top)
    folder(project, "11")
    topic = os.path.join(project, "Bonding_in_hydrocarbons")
    folder(topic)
    shipped = os.path.join(EXAMPLES, "organic", "bonding-in-hydrocarbons")
    chirality = os.path.join(project, "Chirality")
    folder(chirality)
    for calc in (RERUN, OWN):
        shutil.copytree(os.path.join(EXAMPLES, "organic", "chirality",
                                     "ecceqm-" + calc, "stored", calc),
                        os.path.join(chirality, calc), symlinks=True)
    for calc in ("ethane", "ethene", "ethyne"):
        shutil.copytree(os.path.join(shipped, "ecceqm-" + calc, "stored", calc),
                        os.path.join(topic, calc), symlinks=True)
    # ethane: copied from the current shipped data; the others from an older one.
    older = ("exampleStamp", "1 0 0")
    asCopied(os.path.join(topic, "ethane"), ("exampleStamp", open(os.path.join(
        shipped, "ecceqm-ethane", "stored", "stamp")).readline().strip()))
    asCopied(os.path.join(topic, "ethene"), older)
    asCopied(os.path.join(topic, "ethyne"), older, ("annotation", "my own note"))
    asCopied(os.path.join(chirality, RERUN), older, ("job_jobid", "4711"),
             ("launch_machine", "cluster"))
    # Unstamped but as shipped it is ECCE's copy (earlier-copies.txt), and
    # replaced: the user's own differs.
    asCopied(os.path.join(chirality, OWN), ("annotation", "mine now"))
    staleProp = sorted(p for p in os.listdir(os.path.join(topic, "ethene",
                                                          "Props"))
                       if not p.startswith("."))[0]
    os.remove(os.path.join(topic, "ethene", "Props", staleProp))
    shutil.copytree(os.path.join(HERE, "fixtures", "calc-water-opt"),
                    os.path.join(project, "mine"), symlinks=True)
    kept = (("ethane", os.path.join(topic, "ethane")),
            ("ethyne", os.path.join(topic, "ethyne")),
            (RERUN, os.path.join(chirality, RERUN)),
            (OWN, os.path.join(chirality, OWN)),
            ("mine", os.path.join(project, "mine")))
    before = {c: snapshot(p) for c, p in kept}

    def untouched(stage):
        for calc, path in kept:
            now = snapshot(path)
            if now != before[calc]:
                #  Name the files, so a failure says what was rewritten.
                diff = sorted(k for k in set(now) | set(before[calc])
                              if now.get(k) != before[calc].get(k))
                problems.append("%s: %s was changed (%s)"
                                % (stage, calc, ", ".join(diff[:6])))
                for k in diff[:6]:
                    was, got = before[calc].get(k), now.get(k)
                    if isinstance(was, list) and isinstance(got, list):
                        was = [l for l in was if l not in got]
                        got = [l for l in now[k] if l not in before[calc][k]]
                    print("      %s %s %s: %r -> %r" % (stage, calc, k, was, got))

    def refreshed(stage):
        ethene = os.path.join(topic, "ethene")
        if not os.path.exists(os.path.join(ethene, "Props", staleProp)):
            problems.append("%s: stale ethene not replaced (no %s)"
                            % (stage, staleProp))
        elif "exampleStamp\t\t1 0 0" in open(os.path.join(ethene, ".ecce-meta"),
                                              errors="replace").read():
            problems.append("%s: ethene has the old stamp" % stage)
        left = [n for n in os.listdir(topic) if "-example-" in n]
        if left:
            problems.append("%s: left behind: %s" % (stage, left))

    def complete(stage, extra=None):
        got = ex.waitImported(root, [PROJECT], ex.ORGANIC)[PROJECT]
        if sorted(got) != sorted(list(ex.ORGANIC) + ["mine"]):
            problems.append("%s: project holds %s" % (stage, sorted(got)))
        if mark(root) != exampleSetVersion():
            problems.append("%s: mark is %r" % (stage, mark(root)))
        untouched(stage)
        refreshed(stage)

    script = os.path.join(work, "commands")
    with open(script, "w") as f:
        f.write("examples organic\n")
    result = apps.run(display, "organizer", windowTimeout=60, settle=60,
                      env={"ECCE_TEST_ORGANIZER": script},
                      inspect=lambda _d: complete("reopen"))
    if result.crashed:
        problems.append("reopen: the Organizer crashed (%s)" % result.signalName)
    log = result.log or ""
    nAdded = len(ex.ORGANIC) - 4   # all but ethane and the three kept
    if not re.search(r"example progress: 1 of %d - " % nAdded, log):
        problems.append("reopen: progress did not count %d imports" % nAdded)
    if not re.search(r"examples [^:]*: ok %s existing" % PROJECT, log):
        problems.append("reopen: hook did not report the existing project")

    # upgrade: one calculation gone, an older preference and mark
    gone = ex.calcPath(project, "bromide")
    shutil.rmtree(gone)
    with open(os.path.join(project, ".ecce-meta"), "a") as f:
        f.write(META % ("exampleSet", "11"))
    before = {c: snapshot(p) for c, p in kept}
    prefs = os.path.join(os.environ["ECCE_REALUSERHOME"], ".ECCE")
    os.makedirs(prefs, exist_ok=True)
    with open(os.path.join(prefs, "Organizer"), "w") as f:
        f.write("Organizer.ExampleSet:\t11\n")
    result = apps.run(display, "organizer", windowTimeout=60, settle=60,
                      env={"ECCE_NO_EXAMPLE_IMPORT": ""},
                      inspect=lambda _d: complete("upgrade"))
    if result.crashed:
        problems.append("upgrade: the Organizer crashed (%s)" % result.signalName)
    if not re.search(r"example progress: 1 of 1 - ", result.log or ""):
        problems.append("upgrade: progress did not count 1 import")
    if os.path.exists(os.path.join(root, "Examples", "Getting_Started")):
        problems.append("upgrade: an unopened set was imported")
    text = open(os.path.join(prefs, "Organizer")).read()
    if not re.search(r"EXAMPLESET:\s*%s\b" % exampleSetVersion(), text, re.I):
        problems.append("upgrade: the preference says %r" % text.strip())

    # cut off: the set says it is unfinished, one calculation is missing and
    # one was being parsed; the preference is already the current one.
    shutil.rmtree(gone)
    os.remove(os.path.join(topic, "ethene", "Props", staleProp))
    with open(os.path.join(project, ".ecce-meta"), "a") as f:
        f.write(META % ("exampleSet",
                        "unfinished Bonding_in_hydrocarbons/ethene"))
    result = apps.run(display, "organizer", windowTimeout=60, settle=60,
                      env={"ECCE_NO_EXAMPLE_IMPORT": ""},
                      inspect=lambda _d: complete("cut off"))
    if result.crashed:
        problems.append("cut off: the Organizer crashed (%s)" % result.signalName)
    for want in (r"example progress: 1 of 2 - ",
                 r"removing the half imported ethene"):
        if not re.search(want, result.log or ""):
            problems.append("cut off: not in the log: " + want)

    # finished: what the user deletes now stays away
    gone = os.path.join(topic, "ethene")
    shutil.rmtree(gone)
    result = apps.run(display, "organizer", windowTimeout=60, settle=20,
                      env={"ECCE_NO_EXAMPLE_IMPORT": ""})
    if os.path.exists(gone) or "example progress" in (result.log or ""):
        problems.append("deleted: a calculation the user deleted came back")
    untouched("deleted")
    return result


def main():
    msg = apps.versionMismatch()
    if msg:
        print(msg)
        return SKIP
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
    work = tempfile.mkdtemp(prefix="examples-topup-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    problems = []
    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = run(display, data, work, problems)
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin",
                                         "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    if problems:
        print("FAIL  top-up: " + "; ".join(problems))
        print((result.log or "")[-1500:])
    else:
        print("ok    top-up: missing and stale calculations added, current and user-annotated ones untouched")
    if os.environ.get("ECCE_TEST_KEEP"):
        print("kept " + work)
    else:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED" if problems else "PASSED")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
