#!/usr/bin/env python3
"""What the Calculation Editor does until its window shows (#628).

It counts, and times nothing:
  - started by hand it shows at once; only a start by the gateway (-pipe)
    waits for the calculation that follows, and shows without one in the end;
  - a calculation whose settings are stored starts no settings dialog;
  - a new one starts the theory and the run type dialog once each.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402

DIALOG = r"CALCED: (theory|runtype) dialog started for its defaults"


def shown(log):
    return re.findall(r"CALCED: shown (.*)", log or "")


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "calcedstart-localdata")
        problem = sym.makeCalculations(folder, ("g16",))
        if problem:
            results.fail("calced-start", "calculations not made:\n" + problem)
            return
        restorePrefs = fixture.settleUpgradeNotices()
        env = {"ECCE_LOCAL_DATA": folder}
        os.environ["ECCE_LOCAL_DATA"] = folder
        try:
            log = apps.run(display, "calced", windowTimeout=60, settle=8,
                           env=env).log
            sym.check(shown(log) == ["at start"],
                      "started by hand, it waits for nobody", shown(log))

            empty = os.path.join(fixture.stateDir(), "calcedstart.pipe")
            open(empty, "w").close()
            log = apps.run(display, "calced", args=("-pipe", empty),
                           windowTimeout=60, settle=8, env=env).log
            sym.check(shown(log) == ["without an invoke"],
                      "started by the gateway, it waits for the calculation",
                      shown(log))

            url = "file://%s/users/local/proj-g16/w-c2v/" % folder
            log = sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT",
                               ["ready", "button save", "wait 3000", "quit"], url)
            sym.check(sorted(re.findall(DIALOG, log)) == ["runtype", "theory"],
                      "a new calculation starts each settings dialog once",
                      run_tests._tail(log, 15))
            log = sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT",
                               ["ready", "wait 2000", "quit"], url)
            sym.check("CALCED: shown at start" in log
                      and not re.search(DIALOG, log),
                      "with its settings stored it starts none",
                      run_tests._tail(log, 15))
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("calced-start", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
