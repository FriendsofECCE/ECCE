#!/usr/bin/env python3
"""Show core orbitals ticked on a small molecule stays off for a large one.

    tests/apps/modiagram_core_pref_test.py

The core band is on by default for molecules of up to five atoms.  A tick
on CO (tests/modiagram/fixtures/orca-co) was saved and then turned the core
band on for every molecule, so Cr(CO)6 (orca-crco6) drew its ten 1s levels.
Three Builder runs share one preferences file: CO shows its core by
default and is ticked off and on; Cr(CO)6 then opens with the core off;
CO opens with it on again.  Read through the "modiagram <name> coreshown"
script hook, which does not change the checkbox.

Same isolation as modiagram_one_orbital_label_test.py.  Exit 77 (skip)
without an install or Xvfb.
"""
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import fixture                # noqa: E402
import isolate                # noqa: E402
import xdisplay               # noqa: E402

FIXTURES = os.path.join(os.path.dirname(HERE), "modiagram", "fixtures")


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT", "ECCE_MODIAGRAM_SHOWCORE"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    settings = isolate.apply(apps.INSTALL)
    state = settings["ECCE_REALUSERHOME"]
    isolate.killLeftovers(state)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="modiagram-core-pref-")
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)

    #  One preferences file for the three runs, and none left from before.
    for root, _dirs, files in os.walk(state):
        if "wxbuilder.ini" in files:
            os.remove(os.path.join(root, "wxbuilder.ini"))

    with xdisplay.Display() as display:
        log = []
        apps.startServices(display, log)
        if not all(apps.serviceState(display).values()):
            apps.stopServices(display)
            print("FAIL: services did not come up: %s" % log)
            return 1
        queues = os.path.join(state, ".ECCE", "Queues")
        os.makedirs(os.path.dirname(queues), exist_ok=True)
        if not os.path.exists(queues):
            open(queues, "w").close()
        fixture.ensureRealUserAccount()
        restore = fixture.settleUpgradeNotices()
        installed = []
        try:
            urls = {}
            for name, src in (("corepref-co", "orca-co"), ("corepref-crco6", "orca-crco6")):
                url, error = fixture.install(name, source_dir=os.path.join(FIXTURES, src))
                if error:
                    print("FAIL: fixture install %s: %s" % (src, error))
                    return 1
                installed.append(name)
                urls[src] = url
            prefs = os.path.join(state, ".ECCE", "EcceGlobal")
            os.makedirs(os.path.dirname(prefs), exist_ok=True)
            if not os.path.exists(prefs) or "EcceQmMoDiagram" not in open(prefs).read():
                with open(prefs, "a") as handle:
                    handle.write("EcceQmMoDiagram:\ttrue\n")
            authPath = os.path.join(state, "auth.pipe")
            fixture.authFile(authPath, port=int(settings["ECCE_DATASERVER_PORT"]))

            def shown(tag, url, scene):
                """Run the Builder on url with the MO Diagram open and the
                scene; {name: 0|1} from each coreshown line."""
                out = os.path.join(work, tag)
                os.makedirs(out, exist_ok=True)
                with open(os.path.join(out, "scene"), "w") as handle:
                    handle.write("hold 3\n" + scene)
                result = apps.run(display, "builder",
                                  args=("-pipe", authPath, "-context", url),
                                  windowTimeout=120, settle=60,
                                  env={"ECCE_OPEN_PANEL": "MO Diagram",
                                       "ECCE_VIEWER_SCENE": os.path.join(out, "scene"),
                                       "ECCE_VIEWER_SCENE_OUT": out,
                                       "ECCE_REALUSER": fixture.USER,
                                       "ECCE_TEST_DIALOG_CLOSE": "1",
                                       "ECCE_TRANSPARENCY_FALLBACK_MS": "0"})
                check(not result.crashed, "%s: the Builder did not crash" % tag)
                got = {}
                for name in os.listdir(out):
                    if name.endswith(".txt"):
                        text = open(os.path.join(out, name)).read()
                        if text.startswith("showcore "):
                            got[name[:-4]] = int(text.split()[1])
                print("%s: %s" % (tag, got))
                return got

            first = shown("co-tick", urls["orca-co"],
                          "modiagram before coreshown 0\n"
                          "modiagram off core 0\nmodiagram on core 1\n"
                          "modiagram after coreshown 0\n")
            check(first.get("before") == 1, "CO (2 atoms): core shown by default")
            check(first.get("after") == 1, "CO: ticked on again")
            large = shown("crco6", urls["orca-crco6"], "modiagram open coreshown 0\n")
            check(large.get("open") == 0,
                  "Cr(CO)6 (13 atoms) after a tick on CO: core off by default")
            again = shown("co-again", urls["orca-co"], "modiagram open coreshown 0\n")
            check(again.get("open") == 1, "CO opened again: core shown")
        finally:
            for name in installed:
                fixture.remove(name)
            restore()
            apps.stopServices(display)
    if not failures:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
