#!/usr/bin/env python3
"""Builder on a PDB opened as its file argument, as the file manager's Open
With does: the Build menu is enabled, Add Hydrogen adds atoms, the Delete key
on the solvent is recorded (Edit > Undo names it), Ctrl+Z and Undo bring the
water back drawn, and File > Save leaves the original file alone
(#1259, #1248).  181L has HEADER/REMARK records, which ECCE cannot write."""
import hashlib
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402

STRUCTURE = os.path.join(HERE, "..", "fragreaders", "data", "181L.pdb")
SCRIPT = [
    "wait 2500", "info", "resatoms", "residues", "drawnstyles",
    "menuenabled Build|Add Hydrogen",
    "menu Edit|Select Solvent", "wait 500",
    #  The Delete key as a hand test presses it: the frame's key hook.
    "delkey", "wait 500", "info", "resatoms", "residues", "undolabel",
    "ctrlz", "wait 500", "info", "resatoms", "residues", "drawnstyles",
    #  Redo replays the delete on the fragment the undo restored: the same
    #  atoms and residues must go (#1370).
    "redo", "wait 500", "info", "resatoms", "residues",
    "undo", "wait 500", "info", "drawnstyles",
    #  The protein with its crystal waters as a wireframe (#1005).
    "style Wireframe", "wait 800", "saveimage {work}/wireframe-protein.png 1 white",
    "menu Build|Add Hydrogen", "wait 3000", "info",
    "savemenu", "wait 500", "savestate",
    "quit",
]


def digest(path):
    with open(path, "rb") as handle:
        return hashlib.sha256(handle.read()).hexdigest()


def run(display):
    """The Builder log and whether the opened copy kept its bytes and mtime."""
    work = os.path.join(fixture.stateHome(), "builder-pdb-open")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    pdb = os.path.join(work, "181L.pdb")
    shutil.copy2(STRUCTURE, pdb)
    before = (digest(pdb), os.stat(pdb).st_mtime_ns)
    path = os.path.join(work, "open.script")
    with open(path, "w") as handle:
        handle.write("\n".join(SCRIPT).replace("{work}", work) + "\n")
    try:
        auth = fixture.authFile(os.path.join(work, "auth.pipe"),
                                user=fixture.realUser())
        #  Quit asks about the unsaved edits; the dialog hook closes it
        #  without saving.  The script ends in quit, so settle is only a
        #  ceiling: passing runs take up to ~90 s under ctest -j3 load, and
        #  a 90 s ceiling cut the script off at the redo.
        result = apps.run(display, "builder", args=("-pipe", auth, pdb),
                          windowTimeout=60, settle=240,
                          env={"ECCE_BUILDER_SCRIPT": path,
                               "ECCE_FEEDBACK_STDERR": "1",
                               "ECCE_TEST_DIALOG_CLOSE": "1"})
        if "BUILDER:" not in (result.log or ""):
            print("builder: windows=%s rc=%s crashed=%s note=%s"
                  % (result.windows, result.returncode, result.crashed,
                     result.note))
        kept = (digest(pdb), os.stat(pdb).st_mtime_ns) == before
        picture = os.path.join(work, "wireframe-protein.png")
        if os.path.isfile(picture) and os.environ.get("SAVEIMAGE_KEEP"):
            shutil.copy2(picture, os.environ["SAVEIMAGE_KEEP"])
        return result.log or "", kept, wireframeProblems(picture)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def wireframeProblems(picture):
    """Only that something is drawn; the fade and the pale waters are for the
    eye (SAVEIMAGE_KEEP=<dir> keeps the picture) and testWireframeDepth.C."""
    try:
        from PIL import Image
    except ImportError:
        return []
    if not os.path.isfile(picture):
        return ["no wireframe picture"]
    pixels = list(Image.open(picture).convert("RGB").getdata())
    drawn = [p for p in pixels if min(p) < 215]
    if len(drawn) < 500:
        return ["the wireframe picture is blank (%d pixels)" % len(drawn)]
    red = sum(1 for r, g, b in drawn if r > 225 and g < 40 and b < 40)
    print("wireframe: %d pixels drawn, %d in full red" % (len(drawn), red))
    return []


def problemsIn(log, kept, wire=()):
    problems = list(wire)
    for line in log.splitlines():
        if "ECCE_BUILDER_SCRIPT" in line and "FAIL" in line:
            problems.append(line.strip())
    # The note is a wxLogWarning: it is shown in the Builder's message area,
    # not written to the output this test reads.
    m = re.search(r"BUILDER: menuenabled Build\|Add Hydrogen top=(\d) item=(\d)", log)
    if not m or m.groups() != ("1", "1"):
        problems.append("Build > Add Hydrogen not enabled: %s"
                        % (m.group(0) if m else "no line"))
    atoms = [int(n) for n in re.findall(r"BUILDER: atoms=(\d+)", log)]
    res = re.findall(r"BUILDER: resatoms (\S+)", log)
    #  PDB residue names are padded (" CL", "BNZ "): take the whole line.
    nres = [len(r.split(",")) if r else 0
            for r in re.findall(r"BUILDER: residues=([^\n]*)", log)]
    drawn = [int(n) for n in re.findall(r"BUILDER: drawn (\d+) of", log)]
    labels = re.findall(r"BUILDER: undolabel \[(.*)\] enabled=(\d)", log)
    if len(labels) != 1 or "Delete" not in labels[0][0] or labels[0][1] != "1":
        problems.append("the Delete key was not recorded: Edit > Undo is %s"
                        % (labels or "not logged"))
    if len(atoms) != 6 or len(res) != 4 or len(nres) != 4 or len(drawn) != 3:
        problems.append("atoms %s resatoms %s residues %s drawn %s: want 6, 4, 4 "
                        "and 3 lines" % (atoms, res, nres, drawn))
    else:
        if not atoms[1] < atoms[0] or "HOH=" in res[1]:
            problems.append("Delete key on the solvent: atoms %s, %s" % (atoms[:2], res[1]))
        if atoms[2] != atoms[0] or res[2] != res[0]:
            problems.append("Ctrl+Z after the solvent delete: atoms %s residues %s -> %s"
                            % (atoms[:3], res[0], res[2]))
        if drawn[1] != drawn[0]:
            problems.append("Ctrl+Z restored the water undrawn: drawn %s of %s"
                            % (drawn[:2], atoms[0]))
        if not nres[1] < nres[0] or nres[2] != nres[0]:
            problems.append("Delete and Ctrl+Z: residues %s" % nres[:3])
        if atoms[3] != atoms[1] or res[3] != res[1] or nres[3] != nres[1]:
            problems.append("Redo of the solvent delete: atoms %s residues %s, "
                            "%s -> %s" % (atoms[:4], nres, res[1], res[3]))
        if atoms[4] != atoms[0] or drawn[2] != drawn[0]:
            problems.append("Undo after redo: atoms %s drawn %s" % (atoms, drawn))
        if not atoms[5] > atoms[4]:
            problems.append("Add Hydrogen added nothing: atoms %s" % atoms[4:])
    if "BUILDER: save goes to Save As" not in log:
        problems.append("File > Save did not go to Save As")
    if not kept:
        problems.append("the opened PDB file was changed")
    print("%s  181L opened as a file: atoms %s, original kept %s" %
          ("FAIL" if problems else "PASS", atoms, kept))
    return problems


def check(display, results):
    results.checks += 1
    problems = problemsIn(*run(display))
    if problems:
        results.fail("builder-pdb-open", "; ".join(problems))


def main():
    import isolate
    import xdisplay

    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    settings = isolate.apply(apps.INSTALL)
    isolate.killLeftovers(settings["ECCE_REALUSERHOME"])
    os.environ["ECCE_NO_REAP"] = "1"

    with xdisplay.Display() as display:
        log = []
        apps.startServices(display, log)
        try:
            if not all(apps.serviceState(display).values()):
                print("FAIL  services did not come up: %s" % log)
                return 1
            fixture.ensureRealUserAccount()
            restore = fixture.settleUpgradeNotices()
            try:
                out, kept, wire = run(display)
                problems = problemsIn(out, kept, wire)
            finally:
                restore()
        finally:
            apps.stopServices(display)
    if problems:
        print("\n".join("      | " + l for l in out.splitlines()[-30:]))
        #  Last, so the reasons survive when only the tail is kept.
        print("\n".join("      problem: " + p for p in problems))
        print("FAIL  builder pdb open")
        return 1
    print("PASS  builder pdb open")
    return 0


if __name__ == "__main__":
    sys.exit(main())
