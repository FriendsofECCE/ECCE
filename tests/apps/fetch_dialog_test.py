#!/usr/bin/env python3
"""Builder File > Add Structure > From a Database (#959), against the local
server of tests/fetch: a PDB list with its assemblies, a search that finds
nothing, and a crystal of the COD that arrives with its cell.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "fetch"))

import apps                       # noqa: E402
apps.skipUnlessRunnable()
import fetch_test                 # noqa: E402
import fixture                    # noqa: E402
import pbc_edit_test as pe        # noqa: E402

SCRIPT = ["wait 2000", "menuenabled File|From a Database...",
          "menu File|From a Database...", "wait 500",
          "fetchdlg search crambin", "wait 4000", "fetchdlg select 1CRN", "fetchdlg state",
          "fetchdlg search nothinghere", "wait 4000", "fetchdlg state",
          "fetchdlg source cod", "fetchdlg search 9008667", "wait 4000",
          "fetchdlg select 9008667", "fetchdlg state",
          "fetchdlg get", "wait 4000", "fetchdlg state",
          "info"]


def runCase(display, results, case, url, args, verbose, timeout):
    work = os.path.join(fixture.stateHome(), "fetch-dialog")
    os.makedirs(work, exist_ok=True)
    path = os.path.join(work, "fetch.script")
    with open(path, "w") as handle:
        handle.write("\n".join(SCRIPT + ["quit"]) + "\n")
    #  The fixture is a finished calculation: read-only, where the menu entry
    #  is grey and a download is not added. An empty Builder takes it.
    args = args[:args.index("-context")]
    result = apps.run(display, "builder", args=args, windowTimeout=120, settle=timeout,
                      env={"ECCE_BUILDER_SCRIPT": path,
                           "ECCE_FEEDBACK_STDERR": "1",
                           "ECCE_FETCH_SERVER": fetch_test.serve(),
                           "no_proxy": "127.0.0.1"})
    log = result.log or ""
    tail = "\n".join("      | " + l for l in log.splitlines()[-20:])
    if result.crashed:
        results.fail("fetch dialog", "builder CRASHED\n" + tail)
        return
    states = re.findall(r"BUILDER: fetchdlg (.*)", log)
    atoms = re.findall(r"BUILDER: atoms=(\d+) lattice=(\w+)", log)
    for what, ok in (
            ("the menu entry can be chosen",
             "menuenabled File|From a Database... top=1 item=1" in log),
            ("PDB list", any("rows=2 selected=1CRN assemblies=1" in s for s in states)),
            ("nothing found", any("rows=0" in s and "nothing that matches" in s for s in states)),
            ("COD list", any("rows=1 selected=9008667" in s for s in states)),
            ("the window closes and names the file",
             any("shown=0" in s and "9008667.cif" in s and "Cite: " in s for s in states)),
            ("the crystal arrives with its cell",
             bool(atoms) and int(atoms[-1][0]) >= 8 and atoms[-1][1] not in ("no", "0", "none"))):
        if ok:
            print("ok    fetch dialog: " + what)
        else:
            results.fail("fetch dialog: " + what, tail)


def main():
    pe.CASES = (("fetch", SCRIPT, ""),)
    pe.runCase = runCase
    pe.FIXTURE = "fetch-dialog"
    return pe.main()


if __name__ == "__main__":
    sys.exit(main())
