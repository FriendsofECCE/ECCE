#!/usr/bin/env python3
"""Show each orbital in 3-D, the Density Map's tick, headless (#1217).

CH2 triplet (results.h5, alpha and beta):

  * with the MOs panel never opened, choosing One orbital and stepping draw
    the map's orbital as a surface too; steps without a pause draw the last;
  * a step computes the map once and the surface once, although the two
    panels follow each other;
  * unticked, a step changes the map only; ticked again, the map's orbital
    is drawn; closing the map takes the surface with it;
  * beside a docked MOs panel, the table follows the map and the map the
    table; Show surface unticked there is kept until the tick is set again;
  * a step taken while a slow orbital is computed wins;
  * total density and the sum take the surface away, also after a step in the
    sum; the reopened map draws its orbital again;
  * a MOs panel set to a surface keeps it, and the map says why;
  * a rebuilt MOs table (another scan point) keeps the map's orbital.

A polyene of more than 20 atoms: a step gives a coarse map first, then the
full; a map closed in between does not put its plane back into the viewer.

Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402
from mo_click_test import SLOW, state          # noqa: E402
from opdos_panel_test import CH2               # noqa: E402

LONG = os.path.join(REPO, "tests", "builder", "long-fixtures", "polyene")

ALONE = """dmshow 1
mowait done
mosurf first
dmstep 4
mowait done
mosurf step
dmstep 1 2 3
mowait done
mosurf fast
dmspin beta
mowait done
mosurf beta
dmspin alpha
mowait done
dm3d 0
mosurf off
dmstep 5
mowait done
mosurf unticked
dm3d 1
mowait done
mosurf ticked
dmshow 0
hold 1
mosurf density
dmshow 1
mowait done
mosurf again
dmshow 2
hold 1
mosurf sum
dmstep 4
hold 1
mowait done
mosurf sumstep
dmshow 1
mowait done
property Density Map
hold 1
mosurf closed
property Density Map
hold 1
mowait done
mosurf reopened
"""
BESIDE = """dockpane MOs top
list Density Map
hold 1
moclick 4
mowait done
dmstate
mosurf row
dmstep 3
mowait done
mosurf step
moshow 0
dmstep 5
mowait done
mosurf hidden
dm3d 1
mowait done
mosurf asked
"""
SURFACE = """dockpane MOs top
list Density Map
hold 1
mofield Density
mopanel rho
mosurf before
dmshow 1
dmstep 3
hold 1
mowait done
mosurf after
"""
POINT = """dmshow 1
mowait done
dmstep 3
mowait done
mosurf before
dmpoint
hold 1
mowait done
mosurf after
dmstate
"""
SLOWSTEPS = """dmshow 1
mowait running
dmstep 3
mowait running
dmstep 4
mowait done
mosurf last
"""
LARGE = """dm3d 0
dmshow 1
dmstep 2
dmrefine
dmstep 3
dmstate
property Density Map
hold 2
dmstate
dmshow 0
dm3d 1
"""

failures = []


def check(ok, what, detail=""):
    print("%s  %s%s" % ("ok  " if ok else "FAIL", what,
                        "" if ok else ": " + str(detail)))
    if not ok:
        failures.append(what)


def scene(display, folder, url, name, text, panel, env=None):
    out = os.path.join(folder, name)
    os.makedirs(out, exist_ok=True)
    script = os.path.join(out, "scene")
    with open(script, "w") as handle:
        handle.write(text)
    result = apps.run(display, "builder", args=("-context", url),
                      windowTimeout=240, settle=240,
                      env=dict(env or {}, ECCE_OPEN_PANEL=panel,
                               ECCE_VIEWER_SCENE=script,
                               ECCE_VIEWER_SCENE_OUT=out,
                               ECCE_TEST_DIALOG_CLOSE="1"))
    failed = os.path.join(out, "FAILED")
    check(not result.crashed, name + ": the Builder did not crash",
          (result.log or "")[-1500:])
    check(not os.path.exists(failed), name + ": the scene ran to its end",
          open(failed).read() if os.path.exists(failed) else "")
    return out, maps(result.log or "")


def maps(log):
    """What each dm command left in the map: (command, {key: value})."""
    found = []
    for part in log.split("DENSITYMAP: ")[1:]:
        lines = part.splitlines()
        keys = {}
        for line in lines[1:]:
            m = re.match(r"(draw3d|mo|maps|title|grid|why3d|planeinviewer) (.*)", line)
            if m and m.group(1) not in keys:
                keys[m.group(1)] = m.group(2)
        found.append((lines[0].strip(), keys))
    return found


def drawn(out, name, orbital, what):
    st = state(out, name)
    key = "MO " + orbital
    check(st.get("orbital") == key and st.get("selected") == key and
          int(st.get("surface_nodes", 0)) > 0 and
          st.get("surface_visible") == "1", what, st)
    return int(st.get("draws", 0))


def alone(display, folder, url):
    out, dm = scene(display, folder, url, "alone", ALONE, "Density Map")
    check([c for c, _ in dm] == ["dmshow", "dmstep", "dmstep", "dmspin",
                                 "dmspin", "dm3d", "dmstep", "dm3d",
                                 "dmshow", "dmshow", "dmshow", "dmstep",
                                 "dmshow"],
          "alone: every map command reported", dm)
    if len(dm) != 13:
        return
    number, spin = dm[0][1].get("mo", "0 ?").split()
    check(dm[0][1].get("draw3d") == "1", "alone: ticked by default", dm[0])
    check("(HOMO)" in dm[0][1].get("title", ""), "alone: starts at the HOMO",
          dm[0])
    n = drawn(out, "first", "%s %s" % (spin, number),
              "alone: One orbital draws the map's orbital, MOs panel unopened")
    check(n == 1, "alone: drawn once", n)
    check(drawn(out, "step", "alpha 4", "alone: a step draws MO 4") == n + 1,
          "alone: one surface for one step")
    count = [int(k.get("maps", 0)) for _, k in dm]
    check(count[1] == count[0] + 1 and count[2] == count[1] + 3,
          "alone: one map for one step", count)
    check(drawn(out, "fast", "alpha 3", "alone: fast steps end with the last")
          == n + 2, "alone: the ones left behind were not drawn")
    check(dm[2][1].get("mo") == "3 alpha", "alone: the map shows MO 3", dm[2])
    drawn(out, "beta", "beta 3", "alone: the spin choice draws beta MO 3")
    st = state(out, "off")
    check(st.get("surface_visible") == "0",
          "alone: unticking hides the surface, MOs panel closed", st)
    before = st.get("draws")
    st = state(out, "unticked")
    check(st.get("surface_visible") == "0" and st.get("draws") == before and
          st.get("selected") == "MO alpha 3" and dm[6][1].get("mo") == "5 alpha",
          "alone: unticked, a step changes the map only", (st, dm[6]))
    drawn(out, "ticked", "alpha 5", "alone: ticked again, MO 5 is drawn")
    for name, what in (("density", "the total density"),
                       ("sum", "the sum"), ("sumstep", "a step in the sum")):
        st = state(out, name)
        check(st.get("surface_visible") == "0",
              "alone: %s leaves no orbital in 3-D" % what, st)
    drawn(out, "again", "alpha 5", "alone: One orbital again draws it")
    st = state(out, "closed")
    check(st.get("surface_visible") == "0",
          "alone: closing the map takes the surface with it", st)
    drawn(out, "reopened", "alpha 4", "alone: the reopened map draws MO 4")


def beside(display, folder, url):
    out, dm = scene(display, folder, url, "beside", BESIDE, "MOs")
    seen = [k for c, k in dm if c == "dmstate"]
    check(bool(seen) and seen[0].get("mo") == "4 alpha",
          "beside: the map follows the row", dm)
    n = drawn(out, "row", "alpha 4", "beside: the row click draws MO 4")
    check(drawn(out, "step", "alpha 3", "beside: the table follows the map")
          == n + 1, "beside: one surface for one step")
    count = [int(k.get("maps", 0)) for c, k in dm if c in ("dmstate", "dmstep")]
    check(len(count) == 3 and count[1] == count[0] + 1,
          "beside: one map for one step", count)
    st = state(out, "hidden")
    check(st.get("surface_visible") == "0" and st.get("draws") == str(n + 1) and
          st.get("selected") == "MO alpha 5",
          "beside: Show surface unticked is kept, the step only selects", st)
    drawn(out, "asked", "alpha 5", "beside: setting the tick draws again")


def surface(display, folder, url):
    out, dm = scene(display, folder, url, "surface", SURFACE, "MOs")
    old, new = state(out, "before"), state(out, "after")
    check(old.get("surface_type") == "Density" and
          int(old.get("surface_nodes", 0)) > 0,
          "surface: the density surface is drawn", old)
    check(new == old, "surface: a map step leaves it alone", (old, new))
    steps = dict(dm)
    check("surface" in steps.get("dmstep", {}).get("why3d", ""),
          "surface: the map says why there is no 3-D orbital", dm)


def point(display, folder, url):
    out, dm = scene(display, folder, url, "point", POINT, "Density Map")
    n = drawn(out, "before", "alpha 3", "point: a step draws MO 3")
    check(drawn(out, "after", "alpha 3", "point: the rebuilt table keeps MO 3")
          == n + 1, "point: its surface is drawn anew, once")
    check(bool(dm) and dm[-1][0] == "dmstate" and
          dm[-1][1].get("mo") == "3 alpha", "point: the map stays on MO 3", dm)


def large(display, folder, url):
    _, dm = scene(display, folder, url, "large", LARGE, "Density Map")
    steps = dict((c, k.get("grid", "0 0 0").split()) for c, k in dm)
    first, full = steps.get("dmstep"), steps.get("dmrefine")
    check(first and full and float(first[2]) > 1.5 * float(full[2]) > 0,
          "large: a step gives a coarse map, then the full one", steps)
    planes = [k.get("planeinviewer") for c, k in dm if c == "dmstate"]
    check(planes == ["1", "0"],
          "large: closed right after a step, the plane stays away", planes)


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    try:
        print(isolate.describe(isolate.apply(apps.INSTALL)))
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    os.environ["ECCE_NO_REAP"] = "1"
    folder = os.path.join(fixture.stateDir(), "densitymap-3d")
    urls = installLocal(folder, {"ch2": CH2, "polyene": LONG})
    os.environ["ECCE_LOCAL_DATA"] = folder
    restore = fixture.settleUpgradeNotices()
    try:
        with xdisplay.Display() as display:
            alone(display, folder, urls["ch2"])
            beside(display, folder, urls["ch2"])
            out, _ = scene(display, folder, urls["ch2"], "slow", SLOWSTEPS,
                           "Density Map", SLOW)
            check(drawn(out, "last", "alpha 4",
                        "slow: a step during a compute wins") == 1,
                  "slow: the two left behind were not drawn")
            surface(display, folder, urls["ch2"])
            point(display, folder, urls["ch2"])
            large(display, folder, urls["polyene"])
    finally:
        restore()
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
