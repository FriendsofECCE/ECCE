#!/usr/bin/env python3
"""A stored unrestricted singlet stays unrestricted (ECCE-QM).

Three shipped genchem examples (ionisation and electron affinity) are
unrestricted singlets.  Opening Theory Details and pressing OK must not
change that: the regenerated input still has an unrestricted method and the
stored setting is still 1.  Then excited states are asked for on F_anion:
the input generator made such a singlet restricted without a word, while
the dialog showed Unrestricted chosen (greyed).
Exit 77 (skip) without an install or Xvfb.
"""

import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import fixture    # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402
import calced_script_solvation_test as base  # noqa: E402

EXAMPLES = os.path.join(REPO, "data", "client", "examples", "genchem",
                        "ionisation-and-electron-affinity")
NAMES = ["Be_PBE0_neutral", "F_anion", "Li_anion"]
KEY = "ES.Theory.ECCEQM.Unrestricted"


def makeCalc(project, name):
    path = os.path.join(project, name)
    shutil.copytree(os.path.join(EXAMPLES, "ecceqm-" + name, "stored", name), path,
                    symlinks=True)
    meta = os.path.join(path, ".ecce-meta")
    text = open(meta, errors="surrogateescape").read()
    text = re.sub(r"(ecce:state\t\t)[^\n]*", r"\g<1>Ready", text)
    open(meta, "w", errors="surrogateescape").write(text)
    os.makedirs(os.path.join(path, "Inputs"), exist_ok=True)
    return path


def decks(calc):
    found = []
    for root, _dirs, names in os.walk(calc):
        for n in names:
            if n.endswith(".qmin"):
                found.append(open(os.path.join(root, n), errors="replace").read())
    return "\n".join(found)


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "singlet-unrestricted-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(base.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            for example in NAMES:
                calc = makeCalc(project, example)
                log = base.runScript(display, calc, [
                    "details theory", "ready", "wait 3000",
                    "close-details", "button save", "wait 8000"])
                tail = run_tests._tail(log, 40)
                deck = decks(calc)
                methods = re.findall(r"^method\s+(\S+)", deck, re.M)
                print("%s: method %s, stored %s" % (example, methods,
                                                    base.stored(calc, KEY)))
                sym.check("FAIL" not in log and "not generated" not in log,
                          "%s: every step worked" % example, tail)
                sym.check(methods != [] and all(m.startswith("u") for m in methods),
                          "%s: the input is still unrestricted" % example,
                          deck[:600] + "\n" + tail)
                value = base.stored(calc, KEY)
                sym.check(value is not None and value[1] == "1",
                          "%s: the stored setting is still 1" % example, str(value))
            # Excited states on an unrestricted singlet: still unrestricted.
            calc = os.path.join(project, "F_anion")
            log = base.runScript(display, calc, [
                "details theory", "ready", "wait 3000",
                "guiw ES.Theory.TDDFT.Use 1", "close-details",
                "button save", "wait 8000"])
            deck = decks(calc)
            methods = re.findall(r"^method\s+(\S+)", deck, re.M)
            print("F_anion with excited states: method %s" % methods)
            sym.check(re.search(r"^excited_states", deck, re.M) is not None,
                      "F_anion: the input asks for excited states",
                      deck[:600] + "\n" + run_tests._tail(log, 40))
            sym.check(methods != [] and all(m.startswith("u") for m in methods),
                      "F_anion with excited states: the input is still unrestricted",
                      deck[:600])
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("calced-singlet-unrestricted", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
