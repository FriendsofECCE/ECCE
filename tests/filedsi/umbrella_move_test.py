#!/usr/bin/env python3
"""A pull run still finds its umbrella windows after the study was moved or
copied and after the pull run was renamed (#762), for windows that hold the
pull run's name and for older ones that hold its full address.

    umbrella_move_test.py <umbrellaMoveTest>

ECCE_PACK_DIRS names a folder with the GROMACS pack; ctest sets it.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))


def main():
    if len(sys.argv) < 2 or not os.path.isfile(sys.argv[1]):
        print(__doc__)
        return 2
    driver = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory(prefix="ecce-umbmove-") as tmp:
        home = os.path.join(tmp, "home")
        user = os.path.join(tmp, "data", "users", "local")
        os.makedirs(home)
        os.makedirs(user)
        env = dict(os.environ, ECCE_HOME=os.environ.get("ECCE_HOME", REPO),
                   HOME=home, ECCE_REALUSERHOME=home, ECCE_REALUSER="tester",
                   ECCE_LOCAL_DATA=os.path.join(tmp, "data"))
        proj = os.path.join(user, "proj")
        bad = []

        def run(mode, *args):
            p = subprocess.run([driver, mode, user] + list(args), env=env, text=True,
                               capture_output=True, timeout=120)
            print("-- %s %s" % (mode, " ".join(args)))
            print(p.stdout.rstrip())
            if p.returncode:
                print(p.stderr[-1500:])
                bad.append(mode + " " + " ".join(args))

        both = "Pull-w01,Pull-w02"
        run("setup")
        run("windows", "Study", "Pull", both)
        run("windows", "Study", "Pull2", "Pull2-w01")
        # The copy's windows still name the ORIGINAL's address, which exists.
        shutil.copytree(os.path.join(proj, "Study"), os.path.join(proj, "Copy"))
        run("windows", "Copy", "Pull", both)
        run("windows", "Copy", "Pull2", "Pull2-w01")
        shutil.move(os.path.join(proj, "Study"), os.path.join(proj, "Moved"))
        run("windows", "Moved", "Pull", both)
        run("rename", "Moved", "Pull", "Slow")
        run("windows", "Moved", "Slow", both)
        run("windows", "Moved", "Pull2", "Pull2-w01")
        # A new pull run takes the old name: the links tell the two apart.
        run("again", "Moved", "Pull", "-w03")
        run("windows", "Moved", "Slow", both)
        run("windows", "Moved", "Pull", "Pull-w03")
        shutil.copytree(os.path.join(proj, "Moved"), os.path.join(proj, "Copy2"))
        run("windows", "Copy2", "Slow", both)
        run("windows", "Copy2", "Pull", "Pull-w03")
        print("FAILED: " + "; ".join(bad) if bad else "ALL OK")
        return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
