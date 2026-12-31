#!/usr/bin/env python3
"""An MD study's task panels give back their mouse handlers, headless.

    mdtask_handlers_test.py [ROUNDS]          (default 10)

The Ar-liquid GROMACS example is imported into a local project (`gmximport`);
selecting the study shows its graph of MDTaskPanels, selecting another
calculation destroys them.  After ROUNDS of that, the live MDTaskPanel and
ForwardMouseEventHandler counts (`livecount`) must be back where they were
after the first round: each task panel attaches four handlers.  Same
install, isolation and services as monolith_campaign_test.py; exit 77
without an install or Xvfb.
"""

import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import monolith_campaign_test as mc   # noqa: E402
import run_tests                     # noqa: E402

GMX = os.path.join(mc.EX, "genchem", "gases-liquids-solids", "gromacs-ar-liquid")
ROUNDS = 10
COUNTED = ("MDTaskPanel", "ForwardMouseEventHandler")


def counts(o):
    live = mc.liveCounts(o)
    return {c: live.get(c, 0) for c in COUNTED}


def hook(o, line, timeout):
    """The Organizer's answer to a hook line, or "".  Org.ask cannot be used
    here: its answer regex stops at the first colon, and file:// URLs have one."""
    want = "ECCE_TEST_ORGANIZER: %s: " % line
    seen = o.text().count(want)
    o.send(line)
    deadline = time.time() + timeout
    while time.time() < deadline:
        text = o.text()
        if text.count(want) > seen:
            return text.rsplit(want, 1)[1].split("\n", 1)[0].strip()
        if o.proc.poll() is not None:
            break
        time.sleep(0.3)
    return ""


def scenario(display):
    data, urls = mc.localData(["ecceqm"])
    calc = urls["ecceqm"]
    project = calc.rstrip("/").rsplit("/", 1)[0] + "/"
    run = os.path.join(data, "gmxrun")
    shutil.copytree(GMX, run)
    o = mc.Org(display, data)
    try:
        if not mc.check(o.ready, "the Organizer answers its hooks", o.text()[-1500:]):
            return
        made = hook(o, "gmximport %s %s" % (project, run), 240)
        if not mc.check(made.startswith("ok "), "gmximport: %s" % made, o.text()[-1500:]):
            return
        study = made.split()[1]
        time.sleep(5)               # the monitor stores the rest after the answer

        def show(url):
            answer = hook(o, "select " + url, 30)
            time.sleep(2)           # the old context panel goes at idle time
            return answer

        start = counts(o)
        show(study)
        shown = counts(o)
        mc.check(shown["MDTaskPanel"] > start["MDTaskPanel"],
                 "the study shows task panels", "start %s shown %s" % (start, shown))
        show(calc)
        first = counts(o)
        for _ in range(ROUNDS - 1):
            show(study)
            show(calc)
        end = counts(o)
        mc.note("live %s; study shown %s; after 1 round %s; after %d %s"
                % (start, shown, first, ROUNDS, end))
        mc.check(o.proc.poll() is None, "the Organizer survives %d rounds" % ROUNDS,
                 o.text()[-1500:])
        mc.check(end == first,
                 "%d rounds of an MD study's task panels leave no handlers" % ROUNDS,
                 "after 1 round %s, after %d %s (%d task panels per round)"
                 % (first, ROUNDS, end, shown["MDTaskPanel"] - start["MDTaskPanel"]))
    finally:
        o.stop()
        shutil.rmtree(data, ignore_errors=True)


def main():
    global ROUNDS
    if len(sys.argv) > 1 and sys.argv[1].isdigit():
        ROUNDS = int(sys.argv.pop(1))

    def checkApp(display, name, results, verbose=False):
        try:
            scenario(display)
        except Exception as e:      # an error is a finding
            import traceback
            traceback.print_exc()
            mc.check(False, "raised %s" % e)
        if mc.failures:
            results.fail("mdtask_handlers", "; ".join(mc.failures))

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer", "--budget", "1800"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
