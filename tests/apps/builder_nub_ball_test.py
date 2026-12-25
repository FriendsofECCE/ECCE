#!/usr/bin/env python3
"""Builder: a bond stub is a small handle in every style and shape (#506).

    tests/apps/run_tests.py --check builder_nub_ball_test

Headless.  In each display style an atom is added and taken through several
shapes; after each step every stub must have a ball of at most 0.3 A, the
display style of its atom, and in CPK lie on the atom's surface.  Then one
atom gets a style of its own, and a new shape must keep it.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
apps.skipUnlessRunnable()
import builder_nub_shape_test as shapes    # noqa: E402

STYLES = ("Ball And Stick", "Ball And Wireframe", "Stick", "Wireframe", "CPK")
SHAPES = (("Tetrahedral", 4), ("TrigonalBipyramidal", 5), ("Octahedral", 6),
          ("SquarePlanar", 4), ("Linear", 2), ("Cubic", 8))
MAX_BALL = 0.30

STUB = re.compile(r"BUILDER: stub atom=\d+ (\w+) radius=(\S+) length=(\S+) "
                  r"style=(.*?)\|(.*?) atomstyle=(.*?)\|(.*)$")


def steps(log):
    """The stubs of each 'stubs' step: [[(radius, length, style, atomstyle)]]."""
    out, cur = [], []
    for line in log.splitlines():
        m = STUB.search(line)
        if m:
            cur.append((float(m.group(2)), float(m.group(3)),
                        (m.group(4), m.group(5)),
                        (m.group(6), m.group(7).strip())))
        elif "ECCE_BUILDER_SCRIPT: stubs" in line:
            out.append(cur)
            cur = []
    return out


def judge(expect, name, stubs, count, style):
    expect(len(stubs) == count, "%s: %d stubs (%d)" % (name, len(stubs), count))
    if not stubs:
        return
    big = max(s[0] for s in stubs)
    small = min(s[0] for s in stubs)
    expect(big <= MAX_BALL, "%s: largest ball %.2f A" % (name, big))
    expect(small > 0.0 or style == "Wireframe",
           "%s: every stub has a ball (%.2f A)" % (name, small))
    expect(all(s[2] == s[3] and s[3][1] == style for s in stubs),
           "%s: atom and stubs in %s (%s)"
           % (name, style, sorted(set(s[2:] for s in stubs))))
    if style == "CPK":
        near = min(s[1] for s in stubs)
        expect(near > 1.0, "%s: stubs on the atom's surface (%.2f A)"
               % (name, near))


def check(display, results, timeout=120):
    results.checks += 1
    problems = []

    def expect(ok, what):
        print("%s  builder nub ball: %s" % ("ok  " if ok else "FAIL", what))
        if not ok:
            problems.append(what)

    first = "add C %s 8 0 0" % SHAPES[0][0]
    for style in STYLES:
        script = ["wait 3000", "style " + style, first, "stubs"]
        for shape, _ in SHAPES[1:]:
            script += ["addelem C", "add C %s 0 0 0" % shape, "stubs"]
        #  The style chosen again, as Reset Style does.
        script += ["select 0", "style " + style, "stubs", "quit"]
        log = shapes.run(display, "ball-" + style.replace(" ", ""), script)
        got = steps(log)
        wanted = list(SHAPES) + [("style again", SHAPES[-1][1])]
        if len(got) != len(wanted):
            expect(False, "%s: script ran (%d steps)\n%s"
                   % (style, len(got), shapes.tail(log)))
            continue
        for (shape, count), stubs in zip(wanted, got):
            judge(expect, "%s, %s" % (style, shape), stubs, count, style)

    #  Everything in one style, the added atom (13, after benzene's 12) and
    #  its stubs in another.
    for main, own in (("CPK", "Ball And Stick"), ("Ball And Stick", "CPK")):
        log = shapes.run(display, "ball-own-" + own.replace(" ", ""), [
            "wait 3000", "style " + main, first, "select 13 14 15 16 17",
            "style " + own, "stubs", "select 0", "addelem C",
            "add C TrigonalBipyramidal 0 0 0", "stubs", "quit"])
        got = steps(log)
        if len(got) != 2:
            expect(False, "%s in %s: script ran (%d steps)\n%s"
                   % (own, main, len(got), shapes.tail(log)))
            continue
        judge(expect, "%s atom in a %s structure" % (own, main), got[0], 4, own)
        judge(expect, "the same, new shape", got[1], 5, own)
    if problems:
        results.fail("builder-nub-ball", "; ".join(problems))


if __name__ == "__main__":
    #  ctest starts this file itself: without a main it checked nothing.
    import run_tests
    sys.argv[1:1] = ["--check", "builder_nub_ball_test"]
    sys.exit(run_tests.main())
