#!/usr/bin/env python3
"""#1301: an offload ctest run whose -R matches nothing must fail.

Plain `ctest -R typo` exits 0 after running no tests.  Check that (a) ctest
here fails an empty selection under --no-tests=error, and (b) every ctest
invocation in remote-run.sh passes that flag.  (c) A command that hides ctest's
exit status (`ctest; echo rc=$?`) is not called PASS (#1309).
"""
import os, re, subprocess, sys, tempfile

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
src = open(os.path.join(root, "tools/offload/remote-run.sh")).read()

bad = [l.strip() for l in src.splitlines()
       if re.search(r"&& ctest |\bctest -j", l) and "--no-tests=error" not in l]
if bad:
    print("FAIL: ctest invoked without --no-tests=error:\n  " + "\n  ".join(bad))
    sys.exit(1)

with tempfile.TemporaryDirectory() as d:
    open(d + "/CMakeLists.txt", "w").write(
        "cmake_minimum_required(VERSION 3.19)\nproject(t NONE)\nenable_testing()\n"
        "add_test(NAME real COMMAND ${CMAKE_COMMAND} -E true)\n")
    subprocess.run(["cmake", "-S", d, "-B", d + "/b"], check=True, capture_output=True)
    def rc(*a):
        return subprocess.run(["ctest", "--test-dir", d + "/b", *a],
                              capture_output=True).returncode
    if rc("-R", "real", "--no-tests=error") != 0:
        print("FAIL: matching pattern should pass"); sys.exit(1)
    if rc("-R", "nomatch_typo", "--no-tests=error") == 0:
        print("FAIL: empty selection still exits 0"); sys.exit(1)
#  The lines of remote-run.sh that make the verdict, on two logs.
verdict = re.search(r"^if \[ \$rc -eq 0 \] && grep.*?^if .*?verdict=PASS.*?$", src, re.M | re.S)
if not verdict:
    print("FAIL: remote-run.sh does not read ctest's own verdict"); sys.exit(1)
with tempfile.TemporaryDirectory() as d:
    for last, want in (("Errors while running CTest", "FAIL 8"), ("all well", "PASS 0")):
        with open(d + "/log", "w") as f:
            f.write("a test\n" + last + "\nAFTER rc=?\n")
        got = subprocess.run(["bash", "-c", "rc=0; log=$1\n" + verdict[0] + '\necho "$verdict $rc"',
                              "bash", d + "/log"], capture_output=True, text=True).stdout.strip()
        if got != want:
            print("FAIL: %r gives %s, not %s" % (last, got, want)); sys.exit(1)
print("PASS")
