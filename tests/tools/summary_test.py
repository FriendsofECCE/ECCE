#!/usr/bin/env python3
"""tests/summary.py tells failed, skipped and partly skipped tests apart, with
the reason, from both of ctest's logs (#1309)."""
import io
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import summary

LINE = "1/9 Test   #1: %s ......   %s   1.00 sec\n%s"
PRINTED = (LINE % ("whole", "Passed", "CHECKS: 9 of 9 check lines ran\n")
           + LINE % ("part", "Passed", "PARTLY SKIPPED: rotation: no xdotool\n")
           + LINE % ("none", "***Skipped", "")
           + LINE % ("silent", "***Skipped", "")
           + LINE % ("broken", "***Failed", "FAIL a\n")
           + "80% tests passed, 1 tests failed out of 5\n"
           + "\nSkipped: 1\n  none                    no gmx\n\nSlow: 0\n")
LAST = "".join("%s\n1/9 Testing: %s\nOutput:\n%s\n%s\n<end of output>\nTest time =   1.00 sec\n%s\n"
               % ("-" * 58, name, "-" * 58, out, end) for name, out, end in (
    ("matched", "energy 1.6 eV", "Test Pass Reason:\nRequired regular expression found. Regex=[energy]"),
    ("whole", "skipped 3 blank lines\nCHECKS: 9 of 9 check lines ran", "Test Passed."),
    ("part", "PARTLY SKIPPED: rotation: no xdotool", "Test Passed."),
    ("none", "SKIPPED: no gmx", "Test Passed."),
    ("early", "CHECKS: 1 of 9 check lines ran", "Test Passed."),
    ("broken", "FAIL a", "Test Failed.")))


def main():
    failures = []

    def check(ok, what):
        print("%-5s %s" % ("ok" if ok else "FAIL", what))
        if not ok:
            failures.append(what)

    for name, tests in (("printed", list(summary.fromPrinted(PRINTED))),
                        ("LastTest.log", list(summary.fromLastTest(LAST)))):
        state = {t[0]: t[1] for t in tests}
        check(state["whole"] == "passed" and state["broken"] == "failed", name + ": passed and failed")
        check(state["part"] == "part" and state["none"] == "skipped", name + ": part and whole skip")
        check(state.get("matched", "passed") == "passed", name + ": passed by its expected text")
        out = io.StringIO()
        summary.report(tests, {}, out)
        lines = [" ".join(l.split()) for l in out.getvalue().splitlines()]
        check("Partly skipped: 1" in lines and "part rotation: no xdotool" in lines, name + ": the part's reason")
        check("none no gmx" in lines, name + ": the skip's reason")
        check(name == "printed" or "early 1 of 9 check lines" in lines, name + ": few checks run")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
