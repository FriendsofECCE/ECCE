#!/usr/bin/env python3
"""A study's linkbase written by another process is seen (#1463).

    session_reload_test.py <sessionReloadTest binary>

One process holds the study open while a second adds a linked task; the
first must then resolve the new link, and its own save must keep it.
Local data (file://) only; no server is started.
"""

import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))


def main():
    if len(sys.argv) < 2 or not os.path.isfile(sys.argv[1]):
        print("usage: session_reload_test.py <sessionReloadTest>")
        return 2
    driver = sys.argv[1]
    with tempfile.TemporaryDirectory(prefix="ecce-1463-") as tmp:
        home = os.path.join(tmp, "home")
        data = os.path.join(tmp, "data")
        os.makedirs(home)
        os.makedirs(data)
        env = dict(os.environ, ECCE_HOME=os.environ.get("ECCE_HOME", REPO),
                   HOME=home, ECCE_REALUSERHOME=home, ECCE_REALUSER="tester",
                   ECCE_LOCAL_DATA=data)
        # The user's folder: the data root itself takes no projects.
        user = os.path.join(data, "users", "local")
        os.makedirs(user)
        ok = True

        def run(mode):
            p = subprocess.run([driver, mode, user], env=env, text=True,
                               capture_output=True, timeout=120)
            print(p.stdout.rstrip())
            if p.returncode != 0:
                print(p.stderr[-2000:])
            return p.returncode == 0

        ok = run("setup") and ok
        hold = subprocess.Popen([driver, "hold", user], env=env, text=True,
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT)
        first = []
        for line in hold.stdout:
            first.append(line.rstrip())
            if line.startswith("READY"):
                break
        print("\n".join(first))
        ok = run("add") and ok
        rest, _ = hold.communicate("go\n", timeout=120)
        print(rest.rstrip())
        ok = ok and hold.returncode == 0
        print("ALL OK" if ok else "FAILED")
        return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
