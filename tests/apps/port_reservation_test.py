#!/usr/bin/env python3
"""Two test processes are never handed the same port (#1316).

isolate.freePort() used to remember handed-out ports in a set of its own
process, so two apps_* tests of one `ctest -j` run could both take a number
the OS offered twice.  Here a second process holds a port; this process's
freePort() is then offered that port first and must pass it over, and an
explicit ECCE_*_PORT held by the other test is refused by name.  The port is
free again once the holder ends.  No install or display is needed.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
failures = []


def check(ok, what, detail=""):
    print(("ok    " if ok else "FAIL  ") + what + ("" if ok else "  " + str(detail)))
    if not ok:
        failures.append(what)


HOLDER = """
import sys
sys.path.insert(0, %r)
import isolate
port = isolate.freePort()
print(port, flush=True)
sys.stdin.readline()
""" % HERE


def main():
    cache = tempfile.mkdtemp(prefix="ecce-ports-")
    os.environ["XDG_CACHE_HOME"] = cache   # the lock folder, for this test only
    import isolate
    holder = subprocess.Popen([sys.executable, "-c", HOLDER],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    try:
        held = int(holder.stdout.readline())
        offers = iter([held, held, 0])
        real = isolate._offer

        def offer():
            p = next(offers)
            return p if p else real()
        isolate._offer = offer
        got = isolate.freePort()
        isolate._offer = real
        check(got != held, "a port another test holds is passed over", (got, held))
        os.environ["ECCE_TEST_HELD_PORT"] = str(held)
        try:
            isolate._pickPort("ECCE_TEST_HELD_PORT")
            check(False, "an explicit port another test holds is refused")
        except isolate.IsolationError as e:
            check("another running test holds" in str(e) and str(held) in str(e),
                  "an explicit port another test holds is refused by name", e)
    finally:
        holder.stdin.write("\n")
        holder.stdin.close()
        holder.wait(timeout=30)
    check(isolate._reserve(held), "the port is free again once the holder ended")
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
