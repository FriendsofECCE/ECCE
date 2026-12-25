#!/usr/bin/env python3
"""Every tests/**/*_test.py is registered in CMakeLists.txt (or a tests.cmake,
or its directory's run_tests.py) or listed below with the reason it is not.
A forgotten test never runs under a full ctest (#1217)."""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# path prefix -> why ctest does not run it
NOT_REGISTERED = {
    "tests/qm/": "needs a built ecce-qm and ORCA oracles; run by hand with ECCE_QM_EXE",
    "tests/launch/": "needs the chemistry code or an ssh host; run by hand",
    "tests/containers/": "needs podman and systemd; manual by design",
    "tests/windows/": "needs an unpacked Windows install; manual",
    "tests/parsers/g16_name_vs_exponents_test.py": "runs Gaussian 16; run by hand",
    "tests/parsers/orca_epr_test.py": "needs the built libraries, takes no --build",


}

def main():
    text = open(os.path.join(ROOT, "CMakeLists.txt")).read()
    for folder in sorted(os.listdir(os.path.join(ROOT, "src"))):
        own = os.path.join(ROOT, "src", folder, "CMakeLists.txt")
        if os.path.exists(own):
            text += open(own).read()
    for dp, _, fs in os.walk(os.path.join(ROOT, "tests")):
        for f in fs:
            if f.endswith(".cmake"):
                text += open(os.path.join(dp, f)).read()
    missing = []
    for dp, _, fs in os.walk(os.path.join(ROOT, "tests")):
        for f in sorted(fs):
            if not f.endswith("_test.py"):
                continue
            path = os.path.relpath(os.path.join(dp, f), ROOT)
            d = os.path.dirname(path)
            token = path[len("tests/"):-len("_test.py")]
            runner = os.path.join(ROOT, d, "run_tests.py")
            if (f in text or re.search(r"(?<![\w/])" + re.escape(token) + r"(?![\w])", text)
                    or any(path.startswith(p) for p in NOT_REGISTERED)
                    or (os.path.exists(runner) and f in open(runner).read())):
                continue
            missing.append(path)
    for m in missing:
        print("not registered in CMakeLists.txt and not in NOT_REGISTERED: " + m)
    return 1 if missing else 0

if __name__ == "__main__":
    sys.exit(main())
