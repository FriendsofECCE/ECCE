#!/usr/bin/env python3
"""A pack the user installs by hand is offered at once; a shipped one is not (#475).

The packs that come with ECCE (data/client/packs of the install) and carry a
<CodeEntry>, MOPAC among them, stay hidden from File > New until they are ticked
in Edit > Preferences > Codes.  A pack installed by hand with `ecce-pack install`
(here a MOPAC newer than the shipped one, into the user layer) is ticked by the
install: it is offered without a visit to Preferences, also when a choice was
saved before the install.  Unticking it there is kept.  `ecce-pack remove` takes
the tick away with the pack: the shipped MOPAC is hidden again.

Uses the hooks `packs codes` (application types New offers) and
`prefs codes list|tick` of ECCE_TEST_ORGANIZER.  Needs a build with
ECCE_CODE_PACKS=ON, an installed tree and Xvfb.  Exit 77 (skip) without them.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "packs"))

import apps       # noqa: E402
import run_tests  # noqa: E402
import make_fixture  # noqa: E402
import build_pack  # noqa: E402  (its folder is put on sys.path by make_fixture)

failures = []


def check(ok, what, log=""):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        print(log[-1500:])
    return ok


def forget_choice():
    """No choice made in Preferences > Codes, as for a new user."""
    path = os.path.join(os.environ.get("ECCE_REALUSERHOME", os.path.expanduser("~")),
                        ".ECCE", "EcceGlobal")
    if os.path.isfile(path):
        with open(path) as handle:
            keep = [l for l in handle if not l.startswith("Codes.")]
        with open(path, "w") as handle:
            handle.writelines(keep)


def organizer(display, work, data, dirs, steps):
    """The hook's answer to each step, in order (None where it did not answer)."""
    cmds = os.path.join(work, "commands")
    with open(cmds, "w") as handle:
        handle.write("\n".join(steps) + "\n")
    result = apps.run(display, "organizer", windowTimeout=60, settle=25,
                      env={"ECCE_TEST_ORGANIZER": cmds, "ECCE_LOCAL_DATA": data,
                           "ECCE_PACK_DIRS": dirs, "ECCE_PACK_NO_NETWORK": "1"})
    log = result.log or ""
    seq = [l.split("ECCE_TEST_ORGANIZER: ", 1)[1] for l in log.splitlines()
           if "ECCE_TEST_ORGANIZER: " in l]
    answers = [seq[i][len(s) + 2:] if i < len(seq) and seq[i].startswith(s + ": ") else None
               for i, s in enumerate(steps)]
    return answers, log


def offers(answer):
    return set((answer or "").replace(",", " ").split())


def ticked(answer, code):
    return (" %s=on" % code) in (answer or "")


def ecce_pack(args, dirs):
    proc = subprocess.run([sys.executable, os.path.join(str(make_fixture.REPO), "scripts", "ecce-pack")]
                          + args,
                          env=dict(os.environ, ECCE_PACK_DIRS=dirs, ECCE_HOME=apps.INSTALL,
                                   ECCE_PACK_NO_NETWORK="1"),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return proc.returncode, proc.stdout


def run(display):
    work = tempfile.mkdtemp(prefix="ecce-handpacks-")
    data = tempfile.mkdtemp(prefix="ecce-handpacks-data-")
    try:
        user, system = os.path.join(work, "user"), os.path.join(work, "system")
        os.makedirs(user)
        os.makedirs(system)
        dirs = os.pathsep.join((user, system))   # the install's own packs stay in use
        shipped = os.path.join(apps.INSTALL, "data", "client", "packs", "MOPAC", "manifest.json")
        if not check(os.path.isfile(shipped), "the install comes with the MOPAC pack"):
            return
        steps = ["packs codes", "prefs codes list"]

        forget_choice()
        a, log = organizer(display, work, data, dirs, steps)
        check(a[0] is not None and "ECCE-QM" in offers(a[0]),
              "no choice made: ECCE-QM is offered", log)
        check(a[0] is not None and "MOPAC" not in offers(a[0]),
              "no choice made, MOPAC only shipped: MOPAC is not offered", log)
        check(a[1] is not None and not ticked(a[1], "MOPAC"),
              "no choice made, MOPAC only shipped: MOPAC is not ticked", str(a[1]))

        spec = build_pack.read_spec(os.path.join(str(make_fixture.REPO), "packs", "MOPAC", "pack.txt"))
        spec["version"] = "99.0.0"
        zpath = build_pack.build(spec, os.path.join(work, "zip"))
        rc, out = ecce_pack(["install", str(zpath)], dirs)
        check(rc == 0 and os.path.isfile(os.path.join(user, "MOPAC", "manifest.json")),
              "a newer MOPAC pack installs by hand into the user layer", out)

        a, log = organizer(display, work, data, dirs, steps)
        check("MOPAC" in offers(a[0]),
              "no choice made, MOPAC installed by hand: MOPAC is offered", log)
        check(ticked(a[1], "MOPAC"),
              "no choice made, MOPAC installed by hand: MOPAC is ticked", str(a[1]))

        rc, out = ecce_pack(["remove", "MOPAC"], dirs)
        check(rc == 0, "the hand-installed MOPAC is removed", out)
        a, log = organizer(display, work, data, dirs, steps + ["prefs codes tick ECCE-QM on"])
        check(a[0] is not None and "MOPAC" not in offers(a[0]),
              "no choice made, hand-installed MOPAC removed: MOPAC is not offered", log)
        check(a[2] == "ok", "a choice is saved (ECCE-QM ticked), MOPAC not ticked", str(a[2]))

        rc, out = ecce_pack(["install", str(zpath)], dirs)
        check(rc == 0, "the newer MOPAC installs by hand again", out)
        a, log = organizer(display, work, data, dirs, steps)
        check("MOPAC" in offers(a[0]),
              "choice saved before the install: the hand-installed MOPAC is offered", log)
        check(ticked(a[1], "MOPAC"),
              "choice saved before the install: the install ticked MOPAC", str(a[1]))

        rc, out = ecce_pack(["remove", "MOPAC"], dirs)
        check(rc == 0, "the hand-installed MOPAC is removed again", out)
        a, log = organizer(display, work, data, dirs, steps)
        check(a[0] is not None and "MOPAC" not in offers(a[0]) and "ECCE-QM" in offers(a[0]),
              "choice saved, hand-installed MOPAC removed: the shipped MOPAC is hidden", log)
        check(a[1] is not None and not ticked(a[1], "MOPAC"),
              "choice saved, hand-installed MOPAC removed: the tick went with it", str(a[1]))

        rc, out = ecce_pack(["install", str(zpath)], dirs)
        check(rc == 0, "the newer MOPAC installs by hand a third time", out)
        a, log = organizer(display, work, data, dirs,
                           steps + ["prefs codes tick MOPAC off", "packs codes"])
        check("MOPAC" in offers(a[0]), "installed again: MOPAC is offered again", log)
        check(a[2] == "ok" and a[3] is not None and "MOPAC" not in offers(a[3]),
              "unticked in Preferences: MOPAC is no longer offered", log)
        a, log = organizer(display, work, data, dirs, steps)
        check(a[0] is not None and "MOPAC" not in offers(a[0]),
              "unticked in Preferences: MOPAC stays hidden in the next session", log)
    finally:
        shutil.rmtree(work, ignore_errors=True)
        shutil.rmtree(data, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("packs-handinstalled", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
