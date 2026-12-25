#!/usr/bin/env python3
"""The guard of tests/guard: a script that ran none of its checks does not
pass, and a part it skipped is told in one fixed line (#1309)."""
import os
import shutil
import subprocess
import sys
import tempfile

TESTS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

HEAD = """import subprocess, sys
failures = []
def check(ok, what):
    if not ok:
        failures.append(what)
"""
END = "\nsys.exit(1 if failures else 0)\n"
# what: (body, exit status, a line of the output)
CASES = {
    "a check that ran": ("check(True, 'a')" + END, 0, "CHECKS: 2 of 2 check lines ran"),
    "a check that failed": ("check(False, 'a')" + END, 1, ""),
    "an empty list of cases": ("for c in []:\n    check(c, 'a')" + END, 1,
                               "FAIL: 0 of 2 check lines ran, nothing was tested"),
    "left before the checks": ("def main():\n    return 0\n    check(True, 'a')\nsys.exit(main())\n",
                               1, "FAIL: 0 of 2 check lines ran, nothing was tested"),
    "ends without sys.exit": ("if len(sys.argv) > 5:\n    check(True, 'a')\n", 1,
                              "FAIL: 0 of 2 check lines ran, nothing was tested"),
    "all skipped, exit 0": ("print('SKIP: no gmx')\nsys.exit(0)\ncheck(True, 'a')\n", 77,
                            "SKIPPED: no gmx"),
    "all skipped, exit 77": ("print('SKIP  no gmx')\nsys.exit(77)\ncheck(True, 'a')\n", 77,
                             "SKIPPED: no gmx"),
    "a part skipped": ("check(True, 'a')\nprint('SKIPPED rotation: no xdotool')" + END, 0,
                       "PARTLY SKIPPED: rotation: no xdotool"),
    "a crash": ("print('SKIP: x')\nraise ValueError('y')\ncheck(True, 'a')\n", 1, ""),
    "an own exit status": ("sys.exit(3)\ncheck(True, 'a')\n", 3, ""),
    "checks of an imported test": ("import other_test\nother_test.run()\nsys.exit(0)\ncheck(1, 'a')\n",
                                   0, "CHECKS: 0 of 2 check lines ran"),
    "no known check": ("PLAIN", 0, ""),
    "a program of the test": ("r = subprocess.run([sys.executable, sys.argv[0].replace('a_', 'child_')])\n"
                              "check(r.returncode == 0, 'child')" + END, 0,
                              "CHECKS: 2 of 2 check lines ran"),
}


def main():
    if sys.version_info < (3, 12):
        print("SKIP: the guard needs Python 3.12")
        return 77
    failures = []
    #  The guard watches the folder above its own: a small copy of tests/.
    with tempfile.TemporaryDirectory() as top:
        shutil.copytree(os.path.join(TESTS, "guard"), os.path.join(top, "guard"),
                        ignore=shutil.ignore_patterns("__pycache__"))
        with open(os.path.join(top, "other_test.py"), "w") as f:
            f.write("def run():\n    assert 1 + 1 == 2\n")
        with open(os.path.join(top, "child_test.py"), "w") as f:
            f.write(HEAD)       # a check, never called: judged it would fail
        env = dict(os.environ, PYTHONPATH=os.path.join(top, "guard"))
        for what, (body, status, line) in CASES.items():
            path = os.path.join(top, "a_test.py")
            with open(path, "w") as f:
                f.write("print('hello')\n" if body == "PLAIN" else HEAD + body)
            run = subprocess.run([sys.executable, path], env=env, text=True,
                                 capture_output=True, timeout=60)
            said = run.stdout.splitlines()
            good = run.returncode == status and (line in said if line else not
                                                 any("check lines ran" in s for s in said))
            print("%-5s %s" % ("ok" if good else "FAIL", what))
            if not good:
                failures.append(what)
                print("      exit %d, wanted %d; %r %s" % (run.returncode, status, said,
                                                         run.stderr[-300:]))
    print("%d cases, %d failed" % (len(CASES), len(failures)))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
