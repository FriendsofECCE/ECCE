#!/usr/bin/env python3
"""tests/apps refuses an install that was not built from this tree (#1317).

An install of another commit made app tests fail as if the code under test
were broken.  apps.checkInstall() compares the install's BuildId with the
tree's commit: a match runs and names the install, a mismatch or an install
without BuildId is a SKIP (77) that names both, and ECCE_TEST_ANY_BUILD=1
runs anyway.  No install, display or build is needed.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
failures = []


def check(ok, what, detail=""):
    print(("ok    " if ok else "FAIL  ") + what + ("" if ok else "  " + str(detail)))
    if not ok:
        failures.append(what)


def guard(install, **extra):
    env = {k: v for k, v in os.environ.items() if k != "ECCE_TEST_ANY_BUILD"}
    env.update(ECCE_TEST_HOME=install, **extra)
    r = subprocess.run([sys.executable, "-c", "import apps; apps.checkInstall(); print('RAN')"],
                       cwd=HERE, env=env, capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def install(root, name, build_id):
    path = os.path.join(root, name)
    os.makedirs(os.path.join(path, "bin"))
    os.makedirs(os.path.join(path, "data", "client", "config"))
    if build_id is not None:
        with open(os.path.join(path, "data", "client", "config", "BuildId"), "w") as f:
            f.write(build_id + "\n")
    return path


def main():
    tree = subprocess.run(["git", "-C", HERE, "rev-parse", "HEAD"],
                          capture_output=True, text=True).stdout.strip()
    if not tree:
        print("SKIP: not a git checkout")
        return 77
    root = tempfile.mkdtemp(prefix="ecce-install-guard-")
    try:
        rc, out = guard(install(root, "same", tree))
        check(rc == 0 and "RAN" in out and "built from " + tree in out,
              "an install of this tree runs and names its commit", out)
        rc, out = guard(install(root, "stale", "0" * 40))
        check(rc == 77 and "RAN" not in out and "0" * 40 in out and tree in out,
              "an install of another commit is refused, both commits named", out)
        rc, out = guard(install(root, "old", None))
        check(rc == 77 and "no BuildId" in out, "an install without BuildId is refused", out)
        rc, out = guard(os.path.join(root, "stale"), ECCE_TEST_ANY_BUILD="1")
        check(rc == 0 and "RAN" in out, "ECCE_TEST_ANY_BUILD=1 runs anyway", out)
        rc, out = guard(os.path.join(root, "nothing"))
        check(rc == 0 and "RAN" in out, "no install at all is left to the test's own skip", out)
        rc, out = guard(install(root, "tarball", "unknown"))
        check(rc == 0 and "RAN" in out, "an install built without git is not judged", out)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
