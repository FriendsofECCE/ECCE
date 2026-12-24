#!/usr/bin/env python3
"""A large structure opens in the Builder without tables or drawings that
grow faster than the structure, and nothing done meanwhile harms it (#343).

Two water boxes, one 12 times the other: apart from the drawings, the large
one may take at most 2.5 times as long from start to end (starting the
program is most of both).  A pointer passing over the view and the closing
window draw nothing.  A second Open, a delete and a close that wait in the
event queue while the large box opens find a complete structure."""
import os
import re
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402

SMALL, LARGE = 1100, 13200          # molecules of water
problems = []


def check(ok, what, detail=""):
    print("%s  %s%s" % ("ok  " if ok else "FAIL", what, " " + detail if detail else ""))
    if not ok:
        problems.append(what)


def waterBox(path, molecules):
    side = int(round(molecules ** (1 / 3.0) + 0.5))
    with open(path, "w") as f:
        f.write("water\n%d\n" % (3 * molecules))
        for i in range(molecules):
            at = [0.31 * (k + 0.5) for k in (i % side, i // side % side, i // side // side)]
            for j, (name, dx, dy) in enumerate((("OW", 0, 0), ("HW1", .0957, 0),
                                                ("HW2", -.024, .0927))):
                f.write("%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n" % (
                    (i + 1) % 100000, "SOL", name, (3 * i + j + 1) % 100000,
                    at[0] + dx, at[1] + dy, at[2]))
        f.write(" %9.5f %9.5f %9.5f\n" % ((0.31 * side,) * 3))


def run(display, work, path, script):
    """(log, seconds without the drawings, drawings, how it ended)"""
    file = os.path.join(work, "large.script")
    with open(file, "w") as handle:
        handle.write("\n".join(script) + "\n")
    auth = fixture.authFile(os.path.join(work, "auth.pipe"), user=fixture.realUser())
    start = time.time()
    result = apps.run(display, "builder", args=("-pipe", auth) + ((path,) if path else ()),
                      windowTimeout=120, settle=600,
                      env={"ECCE_BUILDER_SCRIPT": file, "ECCE_FEEDBACK_STDERR": "1",
                           "ECCE_TEST_DIALOG_CLOSE": "1", "ECCE_DEBUG_DRAW": "1"})
    seconds = time.time() - start
    log = result.log or ""
    draws = [int(ms) for ms in re.findall(r"\[DRAW\] \S+ (\d+) ms", log)]
    return log, seconds - sum(draws) / 1000.0, draws, result


def atomsIn(log):
    return [int(n) for n in re.findall(r"BUILDER: atoms=(\d+)", log)]


def cases(display, work):
    small, large = os.path.join(work, "small.gro"), os.path.join(work, "large.gro")
    waterBox(small, SMALL)
    waterBox(large, LARGE)

    plain = ["wait 1500", "info", "drawnbonds", "quit"]
    #  The first start of a session is slower than the next ones.
    run(display, work, small, plain)
    _, few, _, _ = run(display, work, small, plain)
    log, many, draws, result = run(display, work, large, plain)
    check(atomsIn(log) == [3 * LARGE], "all atoms", str(atomsIn(log)))
    check("drawn=%d of %d" % (2 * LARGE, 2 * LARGE) in log, "all bonds are drawn")
    check(many <= 2.5 * few, "12 times the atoms, not much longer",
          "%.1f s and %.1f s" % (few, many))
    check(1 <= len(draws) <= 4, "drawings while opening", str(draws))
    check(result.returncode == 0, "ends as asked", str(result.returncode))

    log = run(display, work, large, ["wait 2500", "drawnbonds", "hover 1", "wait 1000",
                                     "bondlen 1 2", "hover 10", "wait 1000", "info", "quit"])[0]
    #  From the settled view on: ten steps of the pointer, then the end.
    after = log.split("bondlen 1 2", 1)[-1]
    check("hover 10: ok" in after and not re.search(r"\[DRAW\]", after),
          "a passing pointer and the end draw nothing",
          "%d drawings" % len(re.findall(r"\[DRAW\]", after)))

    #  Short waits: what waits in the queue comes between them.
    settled = ["wait 400"] * 8
    log, _, _, result = run(display, work, "", [
        "openbusy %s open %s" % (large, small)] + settled + ["info", "drawnbonds", "quit"])
    check(log.find("openbusy: opened") >= 0 and
          log.find("openbusy: opened") < log.find("openbusy: open\n"),
          "a second Open waits for the first")
    check(atomsIn(log) == [3 * SMALL] and
          "drawn=%d of %d" % (2 * SMALL, 2 * SMALL) in log and result.returncode == 0,
          "the second structure is shown whole", "%s rc %s" % (atomsIn(log), result.returncode))

    log, _, _, result = run(display, work, "", [
        "openbusy %s delete" % large] + settled + ["info", "drawnbonds", "quit"])
    check(atomsIn(log) == [3 * LARGE] and result.returncode == 0,
          "Delete with nothing selected leaves the structure",
          "%s rc %s" % (atomsIn(log), result.returncode))

    log, _, _, result = run(display, work, "", ["openbusy %s close" % large, "wait 60000"])
    check("openbusy: opened" in log and result.returncode == 0 and not result.crashed,
          "a close during the load ends the program", "rc %s" % result.returncode)


def main():
    import isolate
    import xdisplay

    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    settings = isolate.apply(apps.INSTALL)
    isolate.killLeftovers(settings["ECCE_REALUSERHOME"])
    os.environ["ECCE_NO_REAP"] = "1"
    #  The same drawing time on every machine's graphics card or none.
    os.environ["LIBGL_ALWAYS_SOFTWARE"] = "1"
    work = os.path.join(fixture.stateHome(), "builder-large-open")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    with xdisplay.Display() as display:
        apps.startServices(display, [])
        try:
            fixture.ensureRealUserAccount()
            restore = fixture.settleUpgradeNotices()
            try:
                cases(display, work)
            finally:
                restore()
        finally:
            apps.stopServices(display)
            shutil.rmtree(work, ignore_errors=True)
    print("%s  builder large open" % ("FAIL" if problems else "PASS"))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
