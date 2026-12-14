#!/usr/bin/env python3
"""Runs make_orca.sh against an isolated ECCE (private HOME, local data, Xvfb) (#564).

    ECCE_TEST_HOME=<install> ECCE_TEST_WRAPPERS=<install bin> \\
        tools/springcourse/isolated_run.py [--shots DIR]

An Organizer is started so ecce-mkdir has a session to ask.  With --shots every
`shot NAME` step of the scripts is photographed (each window of the display, and the
Organizer) into DIR.  Prints each calculation's state afterwards.  Nothing is launched.
"""
import argparse
import os
import re
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tests", "apps"))

import apps       # noqa: E402
import fixture    # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402


def photographer(display, work, out, stop):
    done = set()
    while not stop.is_set():
        for f in sorted(os.listdir(work)):
            if f.endswith(".ready") and f not in done:
                done.add(f)
                name = f[:-6]
                subprocess.run(["import", "-display", display.name, "-window", "root",
                                os.path.join(out, name + "-screen.png")],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                for wid, title in display.windows():
                    slug = re.sub(r"\W+", "_", title).strip("_") or "window"
                    subprocess.run(["import", "-display", display.name, "-window", wid,
                                    os.path.join(out, "%s-%s.png" % (name, slug))],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                open(os.path.join(work, name + ".go"), "w").close()
        time.sleep(0.3)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--shots")
    ap.add_argument("--out", help="copy the finished project and the step logs here")
    ap.add_argument("--display", type=int, default=177)
    args = ap.parse_args()
    try:
        isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    os.environ["ECCE_REALUSER"] = "student"
    xdisplay.SCREEN = "1700x1100x24"
    folder = os.path.join(fixture.stateDir(), "spring-localdata")
    os.makedirs(os.path.join(folder, "users", "local"), exist_ok=True)
    work = os.path.join(fixture.stateDir(), "spring-work")
    os.makedirs(work, exist_ok=True)
    restore = fixture.settleUpgradeNotices()
    rc = 1
    with xdisplay.Display() as display:
        env = display.env()
        env.update(ECCE_LOCAL_DATA=folder, PATH=apps.WRAPPERS + os.pathsep + env["PATH"],
                   SPRING_WORK=work, ECCE_DIAG="1")
        if args.shots:
            os.makedirs(args.shots, exist_ok=True)
            env["SPRING_SHOTS"] = args.shots
        stop = threading.Event()
        if args.shots:
            threading.Thread(target=photographer, args=(display, work, args.shots, stop),
                             daemon=True).start()
        org = subprocess.Popen([os.path.join(apps.WRAPPERS, "ecce-organizer")], env=env,
                               stdout=open(os.path.join(work, "organizer.log"), "w"),
                               stderr=subprocess.STDOUT, start_new_session=True)
        try:
            end = time.time() + 90
            while time.time() < end and not display.windows():
                time.sleep(1)
            time.sleep(8)
            rc = subprocess.run([os.path.join(HERE, "make_orca.sh")], env=env,
                                timeout=3000).returncode
            if args.shots:
                subprocess.run(["import", "-display", display.name, "-window", "root",
                                os.path.join(args.shots, "organizer-ready.png")])
        finally:
            stop.set()
            org.terminate()
    restore()
    if args.out:
        import shutil
        os.makedirs(args.out, exist_ok=True)
        shutil.rmtree(os.path.join(args.out, "springcourse"), ignore_errors=True)
        shutil.rmtree(os.path.join(args.out, "logs"), ignore_errors=True)
        shutil.copytree(os.path.join(folder, "users", "local", "springcourse"),
                        os.path.join(args.out, "springcourse"), symlinks=True)
        shutil.copytree(work, os.path.join(args.out, "logs"))
    for root, dirs, files in os.walk(os.path.join(folder, "users", "local")):
        if ".ecce-meta" in files and "Inputs" in dirs or "Parameters" in dirs:
            m = open(os.path.join(root, ".ecce-meta"), errors="replace").read()
            st = re.search(r"ecce:state\t\t(\S+)", m)
            print("  %-70s %s" % (os.path.relpath(root, folder), st.group(1) if st else "?"))
    return rc


if __name__ == "__main__":
    sys.exit(main())
