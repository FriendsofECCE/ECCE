#!/usr/bin/env python3
"""A script that declares `# ecce-checks: N` fails when fewer than N checks
ran, even if one did (#1309).  The guard of tests/guard alone passes a body
left after its first check; the declared count is what catches that."""
import os
import shutil
import subprocess
import sys
import tempfile

TESTS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

HEAD = """import sys
failures = []
def check(ok, what):
    if not ok:
        failures.append(what)
    return ok
"""
END = "\nsys.exit(1 if failures else 0)\n"
# what: (declared count, body, exit status, a line of the output)
CASES = {
    "all four ran": (4, "for i in range(4):\n    check(True, i)" + END, 0,
                     "COUNTED: 4 of 4 declared checks ran"),
    "left after the first": (4, "def main():\n    for i in range(4):\n"
                                "        if check(True, i):\n            return 0\n"
                                "sys.exit(main())\n", 1,
                             "FAIL: only 1 of 4 declared checks ran"),
    "asserts count": (2, "x = 1\nassert x == 1\nassert x > 0" + END, 0,
                      "COUNTED: 2 of 2 declared checks ran"),
    "an assert short": (3, "x = 1\nassert x == 1" + END, 1,
                        "FAIL: only 1 of 3 declared checks ran"),
    "a part skipped": (4, "check(True, 'a')\nprint('SKIPPED rotation: no xdotool')" + END, 0,
                       "PARTLY SKIPPED: rotation: no xdotool"),
    "all skipped": (4, "print('SKIP: no display')\nsys.exit(77)\ncheck(True, 'a')\n", 77,
                    "SKIPPED: no display"),
    "a failure stays a failure": (4, "check(False, 'a')" + END, 1, ""),
    "zero declared": (0, "check(True, 'a')" + END, 1,
                      "FAIL: declares 0 checks; a test must check something"),
}


def main():
    if sys.version_info < (3, 12):
        print("SKIP: the guard needs Python 3.12")
        return 77
    failures = []
    with tempfile.TemporaryDirectory() as top:
        shutil.copytree(os.path.join(TESTS, "guard"), os.path.join(top, "guard"),
                        ignore=shutil.ignore_patterns("__pycache__"))
        env = dict(os.environ, PYTHONPATH=os.path.join(top, "guard"))
        for what, (count, body, status, line) in CASES.items():
            path = os.path.join(top, "a_test.py")
            with open(path, "w") as f:
                f.write("# ecce-checks: %d\n" % count + HEAD + body)
            run = subprocess.run([sys.executable, path], env=env, text=True,
                                 capture_output=True, timeout=60)
            said = run.stdout.splitlines()
            good = run.returncode == status and (not line or line in said)
            print("%-5s %s" % ("ok" if good else "FAIL", what))
            if not good:
                failures.append(what)
                print("      exit %d, wanted %d; %r %s" % (run.returncode, status, said,
                                                         run.stderr[-300:]))
    print("%d cases, %d failed" % (len(CASES), len(failures)))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
