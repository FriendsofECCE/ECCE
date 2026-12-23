#!/usr/bin/env python3
"""The Calculation Editor's Chemical System thumbnail (#1421).

A Vina calculation (1IEP chain A with imatinib) is opened in the editor with
a real gateway in the session: the editor only asks for the picture, and it
is the gateway that starts the renderer, so without one the box can never
fill.  No Vina run is needed, so the test is short.

    tests/apps/calced_thumbnail_test.py [--build build-cmake] [--pdb 1iep.pdb]
                                        [--keep]

Exit status 77 (skip) without Xvfb, the PDB entry or the build.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import checks  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402
from vina_viewer_test import ask, complexPdb  # noqa: E402

CHECKS = checks.Checks(2, "calced thumbnail")
check = CHECKS

#  The gateway starts these as `cd $ECCE_HOME/bin && ./<app>`, so each one
#  the session may need has to be in the tree install's bin.
APPS = bo.GUI + ("calced", "gateway", "vizthumbnail")


def tail(path, lines=40):
    try:
        return "".join(open(path, errors="replace").readlines()[-lines:])
    except OSError:
        return "(no log)"


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.environ.get(
        "ECCE_TEST_BUILD", os.path.join(REPO, "build-cmake")))
    ap.add_argument("--pdb", default=os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    if not os.path.exists(args.pdb):
        harness.skip("the PDB entry %s is not here" % args.pdb)
    harness.prerequisites(build, ())
    for exe in APPS:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "calcedthumb", {"Vina": "/bin/true"},
                        local=True, keep=args.keep)
    for exe in APPS:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    gw = os.path.join(REPO, "packaging", "gateway")
    for entry in os.listdir(gw):
        if entry.startswith("ecce-"):
            harness.link(os.path.join(gw, entry), os.path.join(s.home, "bin", entry))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    work = os.path.join(s.state, "decks")
    rundir = os.path.join(s.state, "run")
    os.makedirs(work, exist_ok=True)
    os.makedirs(rundir, exist_ok=True)
    cplx = os.path.join(work, "1iep-a.pdb")
    complexPdb(args.pdb, cplx)

    display = None
    gateway = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return CHECKS.report()
        #  Two calculations, because the second editor's request is the one
        #  that used to be lost: the renderer stays up after the first and
        #  the execer kept a startup packet for it (#1421).
        urls = []
        for which in ("one", "two"):
            name = "calcedthumb-%s-%d" % (which, int(time.time()))
            stub = os.path.join(work, name + ".vinain")
            open(stub, "w").write("# placeholder\n")
            url, out = s.create(name, "vina_es", stub, "vina.vinain", rundir,
                                extra=("procs=2", "code=Vina", "pdb=" + cplx))
            if not check(url is not None, "calculation %s created" % which, out):
                return CHECKS.report()
            urls.append(url)

        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     #  Its own window, so the gateway does not open an
                     #  Organizer that would ask for the same picture.
                     "ECCE_GATEWAY_WINDOW": "1",
                     "ECCE_JMS_DEBUG": "1", "ECCE_TIMING": "1",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        gwlog = os.path.join(s.state, "gateway.log")
        with open(gwlog, "w") as log:
            gateway = subprocess.Popen([os.path.join(wrappers, "ecce-gateway")],
                                       env=env, cwd=os.path.join(s.home, "bin"),
                                       stdout=log, stderr=subprocess.STDOUT,
                                       start_new_session=True)
        time.sleep(15)

        def editorDraws(url, which):
            cmdfile = os.path.join(s.state, "calced-%s.cmd" % which)
            open(cmdfile, "w").close()
            logpath = os.path.join(s.state, "calced-%s.log" % which)
            asked = {}
            cenv = dict(env)
            cenv["ECCE_TEST_CALCED"] = cmdfile
            with open(logpath, "w") as log:
                proc = subprocess.Popen([os.path.join(wrappers, "ecce-calced"),
                                         "-context", url], env=cenv,
                                        cwd=os.path.join(s.home, "bin"),
                                        stdout=log, stderr=subprocess.STDOUT,
                                        start_new_session=True)
                try:
                    time.sleep(12)
                    thumb, ink = "", None
                    for _ in range(45):
                        thumb = ask(cmdfile, logpath, proc, "thumbinfo", asked) or ""
                        ink = re.search(r"ink=(\d+)", thumb)
                        if ink and int(ink.group(1)) > 0:
                            break
                        time.sleep(2)
                    check("stored=yes" in thumb,
                          "editor %s: the renderer stored a thumbnail for the "
                          "docking calculation: %s" % (which, thumb or "no answer"))
                    check(bool(ink) and int(ink.group(1)) > 0,
                          "editor %s: the Chemical System box draws the "
                          "structure (#1421): %s" % (which, thumb or "no answer"))
                    ask(cmdfile, logpath, proc, "quit", asked, 60)
                finally:
                    if proc.poll() is None:
                        try:
                            os.killpg(proc.pid, 15)
                            proc.wait(timeout=20)
                        except (OSError, subprocess.TimeoutExpired):
                            pass

        for url, which in zip(urls, ("one", "two")):
            editorDraws(url, which)
        say("  gateway log:\n" + tail(gwlog))
    finally:
        if gateway and gateway.poll() is None:
            try:
                os.killpg(gateway.pid, 15)
                gateway.wait(timeout=30)
            except (OSError, subprocess.TimeoutExpired):
                pass
        if display:
            display.__exit__(None, None, None)
        s.stop()
    return CHECKS.report()


if __name__ == "__main__":
    sys.exit(main())
