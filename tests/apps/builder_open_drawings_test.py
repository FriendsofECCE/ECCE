#!/usr/bin/env python3
"""A structure opened in a running Builder is drawn once or twice, not at
every step of the opening: the drawing is what a large structure waits for
(#343). Also when one is added to it."""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
from builder_large_open_test import atomsIn, check, problems, run, waterBox  # noqa: E402

MOLECULES = 200


def cases(display, work):
    box, other = os.path.join(work, "box.gro"), os.path.join(work, "other.gro")
    waterBox(box, MOLECULES)
    waterBox(other, MOLECULES // 2)
    log, _, _, result = run(display, work, "", [
        "wait 2500", "info", "context file://" + box, "wait 2500", "info",
        "import " + other, "wait 2500", "info", "quit"])
    #  Each "info" prints a line CONTEXTS.
    parts = log.split("CONTEXTS:")
    check(len(parts) == 4 and result.returncode == 0, "the script ran to its end",
          "%d parts, rc %s" % (len(parts), result.returncode))
    if len(parts) != 4:
        return
    check(atomsIn(parts[2])[:1] == [3 * MOLECULES], "the box is open", str(atomsIn(parts[2])))
    for part, what in ((parts[1], "opening"), (parts[2], "adding")):
        n = len(re.findall(r"\[DRAW\]", part))
        check(1 <= n <= 2, "drawings while %s" % what, str(n))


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
    work = os.path.join(fixture.stateHome(), "builder-open-drawings")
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
    print("%s  builder open drawings" % ("FAIL" if problems else "PASS"))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
