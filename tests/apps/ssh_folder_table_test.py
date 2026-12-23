#!/usr/bin/env python3
"""An SSH folder's table costs little work per calculation (#1299).

A folder of 60 calculations is reached through tests/apps/fakessh/ssh.  Its
Total energy column must be right for every kind of calculation (single
structure, scan, IRC, and a scan and an IRC whose energies are in results.h5
only), and only those last two may have results.h5 copied: a copy is a round
trip on the window's thread.  Then a running calculation finishes while the
folder is shown: its cells follow, and the redrawn table does not go back to
the server for every row.  Exit 77 (skip) without an install or Xvfb.
"""
import getpass
import os
import re
import shutil
import sys
import tempfile
import time
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import run_tests  # noqa: E402
import checks     # noqa: E402

FIXTURES = os.path.join(HERE, "fixtures")
EXAMPLES = os.path.join(ROOT, "data", "client", "examples")
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data", "project.ecce-meta")
SCAN = os.path.join(EXAMPLES, "organic/conformations/ecceqm-butane-scan/stored/butane_scan")
IRC = os.path.join(EXAMPLES, "organic/reactions/orca-sn2_irc/stored/sn2_irc")
N = 60
LOCAL_LIMIT = 6.0      # s for N calculations; 0.19 s each was the bug
REDRAW_SCRIPTS = 40    # a script or more per row and redraw was the old cost
PATH_KEYS = ("SCANGEOM", "SCANENERGY", "SCANCOORD", "IRCGEOM", "IRCENERGY",
             "IRCCOORD", "GEOMTRACE", "TEVEC")

CHECKS = checks.Checks(10, "ssh folder table")
check = CHECKS


def values(calc, key):
    text = "".join(ET.parse(os.path.join(calc, "Props", key)).getroot().itertext())
    return [float(v) for v in text.split()]


def cell(energy):
    return ("−" if energy < 0 else "") + "%.6f" % abs(energy)


def setTE(calc, value):
    """A TE that differs from the path's energy, so a cell shows its source."""
    path = os.path.join(calc, "Props", "TE")
    text = open(path).read()
    text, n = re.subn(r">[^<>]+</value>", ">%s</value>" % value, text)
    assert n == 1, path
    open(path, "w").write(text)


def drop(calc, keys):
    props = os.path.join(calc, "Props")
    for key in keys:
        if os.path.exists(os.path.join(props, key)):
            os.remove(os.path.join(props, key))
    meta = os.path.join(props, ".ecce-meta")
    if os.path.exists(meta):
        lines = [l for l in open(meta) if l.split("\t", 1)[0] not in keys]
        open(meta, "w").writelines(lines)


def setState(calc, state):
    meta = os.path.join(calc, ".ecce-meta")
    text, n = re.subn(r"(?m)^(\.\t\S*ecce:state\t[^\t\n]*\t).*$",
                      lambda m: m.group(1) + state, open(meta).read())
    assert n == 1, meta
    with open(meta + ".new", "w") as h:
        h.write(text)
    os.rename(meta + ".new", meta)


def populate(folder):
    """The calculations, and the energy cell each must show."""
    os.makedirs(folder)
    shutil.copy(PROJECT_META, os.path.join(folder, ".ecce-meta"))
    want = {}

    def add(name, source):
        calc = os.path.join(folder, name)
        shutil.copytree(source, calc, symlinks=True)
        want[name] = cell(values(calc, "TE")[0])
        return calc

    for kind in ("scan", "scan-in-file"):
        calc = add(kind, SCAN)
        want[kind] = cell(values(calc, "SCANENERGY")[-1])
        setTE(calc, "-1.5")
    for kind in ("irc", "irc-in-file"):
        calc = add(kind, IRC)
        coord = values(calc, "IRCCOORD")
        at = min(range(len(coord)), key=lambda i: abs(coord[i]))
        want[kind] = cell(values(calc, "IRCENERGY")[at])
        setTE(calc, "-1.5")
    for kind in ("scan-in-file", "irc-in-file"):
        drop(os.path.join(folder, kind), PATH_KEYS)
    nbo = os.path.join(FIXTURES, "calc-water-orca-nbo")   # has results.h5
    opt = os.path.join(FIXTURES, "calc-water-opt")
    setState(add("running", nbo), "Running")
    want["running"] = ""
    i = 0
    while len(want) < N:
        calc = add("calc%02d" % i, opt if i % 6 == 0 else nbo)
        if i % 3 == 1:       # a single point as most codes store it
            drop(calc, ("GEOMTRACE", "TEVEC"))
        i += 1
    return want


def cells(answer):
    return dict(c.split("=", 1) for c in answer.split(" | ")[1:] if "=" in c)


def differences(got, want):
    return "; ".join("%s: %r, expected %r" % (n, got.get(n), want.get(n))
                     for n in sorted(set(got) | set(want)) if got.get(n) != want.get(n))


def run(display):
    work = tempfile.mkdtemp(prefix="ecce-sshtable-")
    try:
        remote = os.path.join(work, "remote")
        folder = os.path.join(remote, "many")
        want = populate(folder)
        address = "sftp://%s@localhost:2299%s" % (getpass.getuser(), remote)
        prefs = os.path.join(display.env()["ECCE_REALUSERHOME"], ".ECCE")
        os.makedirs(prefs, exist_ok=True)
        added = os.path.join(prefs, "AddedServers")
        saved = open(added).read() if os.path.exists(added) else None
        with open(added, "w") as h:
            h.write("ssh\tMany\t%s\t0\n" % address)
        control = os.path.join(work, "cm")
        os.makedirs(control, mode=0o700)
        commands, answers = os.path.join(work, "commands"), os.path.join(work, "answers")
        open(commands, "w").close()
        seen = []

        def command(line, timeout=300):
            with open(commands, "a") as h:
                h.write(line + "\n")
            end = time.monotonic() + timeout
            while time.monotonic() < end:
                rows = (open(answers, encoding="utf-8").read().splitlines()
                        if os.path.exists(answers) else [])
                if len(rows) > len(seen):
                    seen.append(rows[len(seen)])
                    return seen[-1][len(line) + 2:]     # "<command>: <answer>"
                time.sleep(0.05)
            return "no answer"

        def idle(timeout=120):
            end = time.monotonic() + timeout
            last = ""
            while time.monotonic() < end:
                last = command("listing")
                if last.startswith("idle"):
                    break
                time.sleep(0.2)
            return last

        def scripts():
            answer = command("server rtt")
            return int(answer) if answer.isdigit() else -1000

        def inspect(_display):
            o = {"connect": command("server connect Many")}
            command("select %s/" % address)
            idle()
            o["select"] = command("select %s/many/" % address)
            o["listing"] = idle()
            o["energies"] = command("tableenergies")
            o["states"] = command("tablestates")
            before = scripts()
            setState(os.path.join(folder, "running"), "Complete")
            # The Organizer looks at a remote folder's running jobs every 10 s.
            end = time.monotonic() + 90
            while time.monotonic() < end:
                time.sleep(1)
                o["energies2"] = command("tableenergies")
                if cells(o["energies2"]).get("running"):
                    break
            o["states2"] = command("tablestates")
            o["scripts"] = scripts() - before
            return o

        env = {"ECCE_TEST_ORGANIZER": commands, "ECCE_TEST_ORGANIZER_ANSWERS": answers,
               "ECCE_TEST_ORGANIZER_TIMING": "1",
               "PATH": os.path.join(HERE, "fakessh") + os.pathsep + display.env()["PATH"],
               "FAKE_SSH_LOG": os.path.join(work, "ssh.log"),
               "ECCE_SSH_CONTROL_DIR": control, "ECCE_ASKPASS": "/bin/false",
               "ECCE_LOCAL_DATA": os.path.join(work, "local")}
        try:
            result = apps.run(display, "organizer", windowTimeout=60, settle=3,
                              env=env, inspect=inspect)
        finally:
            if saved is None:
                os.remove(added)
            else:
                open(added, "w").write(saved)
        log = result.log or ""
        if not check(not result.crashed and result.inspected, "the Organizer ran", log[-1500:]):
            return
        o = result.inspected
        check(o["connect"].endswith("connected"), "the folder connects", o["connect"])
        check(o["select"] == "ok" and o["listing"].startswith("idle"),
              "the folder is selected and listed", "%s, %s" % (o["select"], o["listing"]))
        got = cells(o["energies"])
        check(got == want, "the table has the energy of all %d calculations" % N,
              differences(got, want))
        states = cells(o["states"])
        check(len(states) == N and states.get("running", "").lower().startswith("running") and
              all(states.get(n) == ("Loaded" if re.match("scan|irc", n) else "Complete")
                  for n in want if n != "running"), "the State cells are right", o["states"])

        copied = re.findall(r"SftpEDSI-copy: get (\S+)", log)
        inFile = {os.path.join(folder, k, "Outputs", "results.h5")
                  for k in ("scan-in-file", "irc-in-file")}
        h5 = [c for c in copied if c.endswith("/results.h5")]
        check(inFile <= set(h5), "results.h5 is read where only it has the energies", h5)
        check(set(h5) <= inFile, "results.h5 of no other calculation is copied",
              "%d copies, e.g. %s" % (len(h5), h5[:4]))

        listed = re.search(r"listing-profile rows=%d list=\S+ metadata=(\S+)" % N, log)
        filled = re.search(r"table-profile rows=%d fill=(\S+)" % N, log)
        spent = float(listed.group(1)) + float(filled.group(1)) if listed and filled else None
        print("      metadata and table of %d calculations: %s s; %d scripts for the redraw"
              % (N, spent, o["scripts"]))
        check(spent is not None and spent < LOCAL_LIMIT,
              "metadata and table take less than %.0f s" % LOCAL_LIMIT, spent)

        want["running"] = cell(values(os.path.join(folder, "running"), "TE")[0])
        got = cells(o["energies2"])
        check(got == want and cells(o["states2"]).get("running") == "Complete",
              "a calculation that finishes while shown gets its state and energy",
              differences(got, want) + " " + o["states2"][:200])
        check(0 <= o["scripts"] <= REDRAW_SCRIPTS,
              "the redrawn table asks the server at most %d times" % REDRAW_SCRIPTS, o["scripts"])
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    def check_app(display, name, results, verbose=False):
        run(display)
        CHECKS.recordOn(results)
    run_tests.checkApp = check_app
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
