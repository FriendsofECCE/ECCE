#!/usr/bin/env python3
"""Which codes the Organizer offers, with and without a code pack (#475), headless.

The ECCE_TEST_ORGANIZER hook `packs codes` answers with the application
types of the "New ... Calculation" entries.  Without packs MOPAC is not
offered and ECCE-QM and Vina are; after `ecce-pack install` of the MOPAC pack
(folder from ECCE_PACK_DIRS) it is; after `ecce-pack remove` it is gone again.
Gaussian-09 is retired: not offered with its pack either.  Before the user
chooses in Preferences > Codes only ECCE's own programs are offered, so each
launch ticks every code (`prefs codes all`) before the answer that counts.

Needs a build with ECCE_CODE_PACKS=ON, an installed tree and Xvfb (same
isolation as run_tests.py); the hook is stage 2 of #475, so until then this
fails.  Exit 77 (skip) without an install or Xvfb.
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


def offered(display, packdirs, data, work, default=False):
    """The codes New offers with every code ticked in Preferences > Codes;
    with default=True also those offered before any choice, as (default, all)."""
    cmds = os.path.join(work, "commands")
    with open(cmds, "w") as handle:
        handle.write("packs codes\nprefs codes all\npacks codes\n")
    result = apps.run(display, "organizer", windowTimeout=60, settle=25,
                      env={"ECCE_TEST_ORGANIZER": cmds, "ECCE_LOCAL_DATA": data,
                           "ECCE_PACK_DIRS": packdirs, "ECCE_PACK_NO_NETWORK": "1"})
    log = result.log or ""
    answers = [set(line.split("packs codes: ", 1)[1].replace(",", " ").split())
               for line in log.splitlines() if "ECCE_TEST_ORGANIZER: packs codes: " in line]
    ticked = answers[1] if len(answers) > 1 else None
    if default:
        return (answers[0] if answers else None), ticked, log
    return ticked, log


def expect(ok, what, log=""):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        print(log[-800:])


def run(display):
    work = tempfile.mkdtemp(prefix="ecce-packsgui-")
    data = tempfile.mkdtemp(prefix="ecce-packsgui-data-")
    try:
        user, system = os.path.join(work, "user"), os.path.join(work, "system")
        os.makedirs(user)
        os.makedirs(system)
        none = os.path.join(work, "none")       # in place of the packs that come with ECCE
        os.makedirs(none)
        dirs = os.pathsep.join((user, system, none))
        cli = os.path.join(make_fixture.REPO, "scripts", "ecce-pack")
        fixtures = make_fixture.build_all(os.path.join(work, "fx"))
        env = dict(os.environ, ECCE_PACK_DIRS=dirs, ECCE_HOME=str(make_fixture.REPO))

        unasked, codes, log = offered(display, dirs, data, work, default=True)
        expect(unasked is not None and codes is not None, "the hook `packs codes` answers", log)
        unasked, codes = unasked or set(), codes or set()
        expect("ECCE-QM" in unasked and "Vina" not in unasked,
               "no choice made: ECCE-QM is offered, Vina is not", log)
        expect({"ECCE-QM", "Vina"} <= codes, "no packs, all ticked: ECCE-QM and Vina are offered", log)
        expect("Gaussian-09" not in codes and "MOPAC" not in codes,
               "no packs: Gaussian-09 and MOPAC are not offered", log)

        subprocess.run([sys.executable, cli, "install", str(fixtures["good"])], env=env, check=False)
        mopac = build_pack.build(build_pack.read_spec(os.path.join(make_fixture.REPO, "packs", "MOPAC", "pack.txt")),
                                 os.path.join(work, "zip"))
        subprocess.run([sys.executable, cli, "install", str(mopac)], env=env, check=False)
        codes, log = offered(display, dirs, data, work)
        expect(codes is not None and "MOPAC" in codes, "MOPAC pack installed: MOPAC is offered", log)
        expect(codes is not None and "Gaussian-09" not in codes,
               "G09 pack installed: Gaussian-09, retired, is still not offered", log)

        subprocess.run([sys.executable, cli, "remove", "MOPAC"], env=env, check=False)
        codes, log = offered(display, dirs, data, work)
        expect(codes is not None and "MOPAC" not in codes,
               "MOPAC pack removed: MOPAC is not offered", log)
    finally:
        shutil.rmtree(work, ignore_errors=True)
        shutil.rmtree(data, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("packs-offered", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
