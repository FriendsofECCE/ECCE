#!/usr/bin/env python3
"""The Builder's window answers while a large structure opens (#343): no
pause of the event loop outside the drawing may reach GNOME's 'not
responding' limit of 5 s. Measured with ECCE_STALL_LOG on a water box of
50,001 atoms opened in a running Builder.

A drawing is one call that no yield could divide, and its time depends on
the graphics card (software here), so the samples taken inside the drawing
are not counted.

builder_large_open_stalls_test.py [MOLECULES]
ECCE_STALLS_REPORT=FILE keeps the stall log with the calls named."""
import bisect
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import organizer_stalls_test as stalls          # noqa: E402
from builder_large_open_test import atomsIn, check, problems, waterBox  # noqa: E402

MOLECULES = 16667
LIMIT = 5.0           # s, Mutter's check-alive-timeout
SAMPLE = 0.5          # s between the stall log's samples
DRAWING = re.compile(r"GLRender|ChemDisplay::|SoWxRenderArea::redraw|SoGLRenderAction|libgallium|"
                     r"libGLX|libnvidia")
#  The 5 s limit depends on the machine: a fast one stays under it at 50,000
#  atoms even without the repair. These calls cost 4 s of the 8 s pause on a
#  slower one and should cost nothing, on any machine.
AVOIDABLE = re.compile(r"GridModel::sort(Grid|Rows)|Builder::atomsOutsideView|UnitCellPanel::hasCell")
AVOIDABLE_LIMIT = 1.0  # s, two samples


def pauses(text):
    """[(gap seconds, seconds outside drawing, [calls])] of a stall log."""
    out = []
    for block in re.split(r"(?m)^(?=\S+\tbuilder\t)", text):
        head = re.match(r"\S+\tbuilder\t\d+\t([\d.]+) s\tgap", block)
        if not head:
            continue
        calls = re.findall(r"(?m)^\t[\d.]+ s\t(.*)$", block)
        loading = [c for c in calls if not DRAWING.search(named(c))]
        out.append((float(head.group(1)), SAMPLE * len(loading), loading))
    return out


_known = []


def named(text):
    """The log with builder+0x... replaced by function names."""
    if not _known:
        _known.extend(stalls.symbols(os.path.join(apps.INSTALL, "bin", "builder")) or [(0, "?")])

    def name(m):
        at = bisect.bisect_right(_known, (int(m.group(1), 16), "\x7f")) - 1
        return _known[at][1] if at >= 0 else m.group(0)
    return re.sub(r"\bbuilder\+(0x[0-9a-f]+)", name, text)


def cases(display, work, molecules):
    box = os.path.join(work, "box.gro")
    waterBox(box, molecules)
    script = os.path.join(work, "open.script")
    with open(script, "w") as f:
        f.write("\n".join(["wait 1500", "context file://" + box, "info", "wait 1500",
                           "quit"]) + "\n")
    stall = os.path.join(work, "open.stall")
    auth = fixture.authFile(os.path.join(work, "auth.pipe"), user=fixture.realUser())
    result = apps.run(display, "builder", args=("-pipe", auth), windowTimeout=120,
                      settle=600,
                      env={"ECCE_BUILDER_SCRIPT": script, "ECCE_FEEDBACK_STDERR": "1",
                           "ECCE_TEST_DIALOG_CLOSE": "1", "ECCE_DEBUG_DRAW": "1",
                           "ECCE_STALL_LOG": stall})
    log = result.log or ""
    text = open(stall, errors="replace").read() if os.path.exists(stall) else ""
    report = os.environ.get("ECCE_STALLS_REPORT")
    if report:
        with open(report, "w") as f:
            f.write(named(text))
    check(atomsIn(log)[:1] == [3 * molecules], "the box is open", str(atomsIn(log)[:1]))
    check(result.returncode == 0, "ends as asked", str(result.returncode))
    found = pauses(text)
    check(bool(found), "the stall log has pauses", stall)
    draws = [int(ms) for ms in re.findall(r"\[DRAW\] \S+ (\d+) ms", log)]
    print("pauses (s, outside drawing):", [(g, l) for g, l, _ in found])
    print("drawings (ms):", draws)
    worst = max(found, key=lambda p: p[1]) if found else (0, 0, [])
    for call in worst[2]:
        print("   ", named(call)[:300])
    check(worst[1] < LIMIT, "longest pause outside drawing under %.0f s" % LIMIT,
          "%.1f s of a %.2f s pause" % (worst[1], worst[0]))
    avoidable = [named(c) for _, _, calls in found for c in calls if AVOIDABLE.search(named(c))]
    for call in avoidable:
        print("   avoidable:", call[:300])
    check(SAMPLE * len(avoidable) < AVOIDABLE_LIMIT,
          "sorting, the view check and the cell check take under %.0f s" % AVOIDABLE_LIMIT,
          "%.1f s in %d samples" % (SAMPLE * len(avoidable), len(avoidable)))


def main():
    import isolate
    import xdisplay

    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if sys.platform != "linux":
        print("SKIP: ECCE_STALL_LOG names calls on Linux only")
        return 77
    molecules = int(sys.argv[1]) if len(sys.argv) > 1 else MOLECULES
    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    settings = isolate.apply(apps.INSTALL)
    isolate.killLeftovers(settings["ECCE_REALUSERHOME"])
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["LIBGL_ALWAYS_SOFTWARE"] = "1"
    work = os.path.join(fixture.stateHome(), "builder-large-open-stalls")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    with xdisplay.Display() as display:
        apps.startServices(display, [])
        try:
            fixture.ensureRealUserAccount()
            restore = fixture.settleUpgradeNotices()
            try:
                cases(display, work, molecules)
            finally:
                restore()
        finally:
            apps.stopServices(display)
            shutil.rmtree(work, ignore_errors=True)
    print("%s  builder large open stalls" % ("FAIL" if problems else "PASS"))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
