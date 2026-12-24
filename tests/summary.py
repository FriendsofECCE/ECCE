#!/usr/bin/env python3
"""What a test run comes down to: failed, skipped with the reason, slow.

    tests/summary.py BUILD-FOLDER | LOG-FILE

ctest runs this at the end (CTestCustom.cmake). A test that skips without a line
that says so is only seen in what ctest printed. A log is what ctest printed
with --output-on-failure, or Testing/Temporary/LastTest.log.
"""

import glob
import os
import re
import sys

WHY = re.compile(r"^\W*(?:skip(?:ped|ping|s)?\b(?! cases?:)[:\s-]*)(.*)", re.I)
PRINTED = re.compile(r"\d+/\d+ +Test +#\d+: (\S+) \.*\s*(.*?)\s+([\d.]+) sec")


def fromLastTest(text):
    """(name, state, seconds, output) of every test in LastTest.log."""
    for part in re.split(r"^-{58}\n(?=\d+/\d+ Testing: )|^(?=\d+/\d+ Testing: )", text, flags=re.M):
        name = re.match(r"\d+/\d+ Testing: (\S+)", part or "")
        if not name:
            continue
        took = re.search(r"^Test time = +([\d.]+) sec", part, re.M)
        out = part.split("Output:\n", 1)[-1].split("<end of output>")[0]
        end = part.split("<end of output>")[-1]
        lines = out.split("\n")
        #  This log calls a skipped test passed and a stopped one failed.
        state = ("failed" if "Test Passed." not in end else
                 "skipped" if any(WHY.match(l.strip()) for l in lines) else "passed")
        yield name[1], state, float(took[1]) if took else 0.0, lines


def fromPrinted(text):
    """The same from what ctest printed."""
    now = None
    for line in text.split("\n"):
        m = PRINTED.search(line)
        if m:
            if now:
                yield now
            word = m[2]
            state = ("passed" if word == "Passed" else "skipped" if "Skip" in word else
                     "timeout" if "Timeout" in word else
                     "disabled" if "Disabled" in word else "failed")
            now = (m[1], state, float(m[3]), [])
        elif now and re.match(r"\s*Start +\d+: |\d+% tests passed", line):
            yield now
            now = None
        elif now:
            now[3].append(line)
    if now:
        yield now


def limits(build):
    """name -> TIMEOUT of the build's tests."""
    found = {}
    for path in glob.glob(os.path.join(build, "CTestTestfile.cmake")) + \
            glob.glob(os.path.join(build, "src", "*", "CTestTestfile.cmake")):
        with open(path, errors="replace") as f:
            for m in re.finditer(r'^set_tests_properties\(\[?=*\[?([^\]\s]+?)\]?=*\]? .*?\bTIMEOUT "(\d+)"',
                                 f.read(), re.M):
                found[m[1]] = float(m[2])
    return found


def reason(output):
    """The last line that says why a test was skipped."""
    for line in reversed(output):
        m = WHY.match(line.strip())
        if m and m[1]:
            return m[1]
    said = [l.strip() for l in output if l.strip()]
    return said[-1] if said else "(its output is not in this log; see LastTest.log)"


def firstFault(state, output):
    if state == "timeout":
        return "stopped at its time limit"
    for pattern in (r"^\W*FAIL(?!URES|ED\b)\b", r"^\w*(Error|Expired|Exception)\b|^[\w.]+Error: ", r"FAILED"):
        for line in output:
            if re.search(pattern, line.strip()):
                return line.strip()
    return ""


def report(tests, limit, out=sys.stdout):
    def table(title, rows):
        out.write("\n%s: %d\n" % (title, len(rows)))
        for row in rows:
            out.write(("  %-36s %s" % row)[:150].rstrip() + "\n")

    tests = [(n, "timeout" if s == "failed" and t >= limit.get(n, t + 1) else s, t, o)
             for n, s, t, o in tests]
    out.write("\n==== The run in short: %d tests, %d passed ====\n"
              % (len(tests), sum(t[1] == "passed" for t in tests)))
    table("Failed", [(n, firstFault(s, o)) for n, s, _, o in tests if s in ("failed", "timeout")])
    table("Skipped, whole or in part", [(n, reason(o)) for n, s, _, o in tests if s == "skipped"])
    #  Slow: more than half of the limit, or one of the five longest over 5 min.
    longest = sorted((t[2] for t in tests), reverse=True)[:5]
    slow = [(n, "%.0f s%s" % (t, " of %.0f" % limit[n] if n in limit else ""))
            for n, _, t, _ in sorted(tests, key=lambda x: -x[2])
            if (n in limit and t > limit[n] / 2) or (t > 300 and t in longest)]
    table("Slow", slow)
    stretched = [l.strip() for t in tests for l in t[3] if l.startswith("patience: ")]
    if stretched:
        out.write("\nLimits stretched on a busy machine: %d\n" % len(stretched))


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    path, limit = argv[1], {}
    if os.path.isdir(path):
        limit = limits(path)
        folder = os.path.join(path, "Testing", "Temporary")
        #  ctest gives the log its final name only after this script.
        logs = [p for p in glob.glob(os.path.join(folder, "LastTest.log*"))]
        if not logs:
            print("no log under %s" % folder)
            return 0
        path = max(logs, key=os.path.getmtime)
    with open(path, errors="replace") as f:
        text = f.read()
    report(fromLastTest(text) if re.search(r"^\d+/\d+ Testing: ", text, re.M)
           else fromPrinted(text), limit)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
