#!/usr/bin/env python3
"""
Does a detail value set in code reach the generated input file?

    ./export_flags_test.py

GUIValues::dumpKeyVals() writes a key into the .param file a code's input
generator reads only when m_sensitive and m_write are both set, and
DetailsModel fills m_sensitive from the widget's enabled state.  GUIValue had
no constructor, so a value made in code rather than read back from a dialog's
dump left both flags holding whatever the memory held, and that decided what
the code was asked to compute.  A manual Vina search box reached the deck as
a 20 A cube at the origin and the run completed anyway (#1367).

This checks the rule rather than today's callers: every site that makes a
GUIValue happens to set both flags by hand, so nothing would notice if the
defaults were wrong again.  It also checks the flags still do their job, so
the fix cannot be "export everything".

Compiles testExportFlags.C against build-cmake/libecceutil.a, as
run_tests.py does.  Needs g++ and that library; SKIPs otherwise.
"""

import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
UTIL = os.path.join(ROOT, "build-cmake", "libecceutil.a")


def main():
    if not shutil.which("g++") or not os.path.exists(UTIL):
        print("SKIP  needs g++ and %s" % UTIL)
        return 0
    work = tempfile.mkdtemp(prefix="ecce-export-flags-")
    try:
        exe = os.path.join(work, "testExportFlags")
        build = subprocess.run(
            ["g++", "-O0", "-w", "-I", os.path.join(ROOT, "include"),
             "-o", exe, os.path.join(HERE, "testExportFlags.C"),
             os.path.join(ROOT, "src", "tdat", "calcorg", "GUIValues.C"),
             UTIL], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if build.returncode != 0:
            print("FAIL  driver did not compile:\n%s"
                  % build.stdout.decode("utf-8", "replace"))
            return 1
        out = subprocess.run([exe], stdout=subprocess.PIPE)
        text = out.stdout.decode("utf-8", "replace")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print(text, end="")
    checks = text.count("ok   ") + text.count("FAIL ")
    if out.returncode != 0 or checks != 4:
        print("FAIL  %d of 4 checks ran, driver exit %d"
              % (checks, out.returncode))
        return 1
    print("PASS  %d checks" % checks)
    return 0


if __name__ == "__main__":
    sys.exit(main())
