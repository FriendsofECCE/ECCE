#!/usr/bin/env python3
"""Salt bridges in the Vina Poses panel, end to end (#1295).

The 1IEP chain A receptor is stored as a Vina calculation.  Benzoate, an SDF
with hydrogens, bond orders and M CHG, is added through the Builder's Add
Structure, then docked into a 8 A box on Lys271 through the Calculation
Editor and Launch.  The Builder's `poses contacts 1` must report
saltbridges=N, N >= 1, with a Lys/Arg marked "+".  The same ligand without
hydrogens must be reported unjudged, with the reason.

    tests/apps/vina_saltbridge_test.py [--build build-cmake] [--keep]

Exit status 77 (skip) without vina, Xvfb, import, the PDB entry or the build.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
import vina_viewer_test as vv  # noqa: E402
from harness import say  # noqa: E402

check = vv.check
LYS271_NZ = (22.4, 54.2, 15.1)


def dock(s, display, env, wrappers, work, rundir, receptor, sdf, tag):
    """Stores receptor + sdf as a Vina calculation, runs it, returns the
    `poses contacts 1` line (or None)."""
    name = "sb-%s-%d" % (tag, int(time.time()))
    stub = os.path.join(work, name + ".vinain")
    open(stub, "w").write("# placeholder; the editor writes the real deck\n")
    url, out = s.create(name, "vina_es", stub, "vina.vinain", rundir,
                        extra=("procs=2", "code=Vina", "pdb=" + receptor))
    if not check(url is not None, "%s: calculation created" % tag):
        say(out)
        return None
    benv = dict(env)
    benv.pop("ECCE_TEST_CALCED", None)
    text, _ = bo.runScript(s, display, benv, wrappers, ["-context", url],
                           ["wait 8000", "import " + sdf, "wait 2000",
                            "vinaligandinfo", "save", "wait 3000", "quit"],
                           os.path.join(s.state, "png"), tag + "-add")
    m = re.search(r"vinaligandinfo: ligandatoms=(\d+-\d+)", text)
    if not check(bool(m), "%s: the added structure is the stored ligand" % tag):
        return None
    ligand = m.group(1)
    say("    %s ligand atoms %s" % (tag, ligand))

    cmdfile = os.path.join(s.state, "calced-%s.cmd" % tag)
    open(cmdfile, "w").close()
    logpath = os.path.join(s.state, "calced-%s.log" % tag)
    asked = {}
    cenv = dict(env, ECCE_TEST_CALCED=cmdfile)
    with open(logpath, "w") as log:
        proc = subprocess.Popen([os.path.join(wrappers, "ecce-calced"), "-context", url],
                                env=cenv, cwd=os.path.join(s.home, "bin"),
                                stdout=log, stderr=subprocess.STDOUT,
                                start_new_session=True)
        try:
            time.sleep(12)

            def ask(cmd, seconds=180):
                return vv.ask(cmdfile, logpath, proc, cmd, asked, seconds)

            say("    runtype -> %s" % ask("runtype Docking (Vina)"))
            landed = ""
            for _ in range(60):
                landed = ask("details ES.Runtype.Vina.BoxAuto", 30) or ""
                if "ES.Runtype.Vina.BoxAuto=" in landed:
                    break
                time.sleep(1)
            check("ES.Runtype.Vina.BoxAuto=" in landed,
                  "%s: run type values reached the editor" % tag)
            time.sleep(3)
            for key, val in (("ES.Runtype.Docking.LigandAtoms", ligand),
                             ("ES.Runtype.Vina.BoxAuto", "0"),
                             ("ES.Runtype.Vina.BoxCenterX", "%.1f" % LYS271_NZ[0]),
                             ("ES.Runtype.Vina.BoxCenterY", "%.1f" % LYS271_NZ[1]),
                             ("ES.Runtype.Vina.BoxCenterZ", "%.1f" % LYS271_NZ[2]),
                             ("ES.Runtype.Vina.BoxSizeX", "8"),
                             ("ES.Runtype.Vina.BoxSizeY", "8"),
                             ("ES.Runtype.Vina.BoxSizeZ", "8"),
                             ("ES.Runtype.Vina.Exhaustiveness", "4"),
                             ("ES.Runtype.Vina.NumPoses", "4"),
                             ("ES.Runtype.Vina.Seed", "7")):
                ask("detail %s %s" % (key, val))
            say("    save -> %s" % ask("save", 300))
            ask("quit", 60)
        finally:
            if proc.poll() is None:
                try:
                    os.killpg(proc.pid, 15)
                    proc.wait(timeout=20)
                except (OSError, subprocess.TimeoutExpired):
                    pass
    rc, _ = s.launch(url)
    check(rc == 0, "%s: Launch ran to the end" % tag)
    state = s.waitState(url, seconds=1800)
    if not check(state == "completed", "%s: reached completed (last: %s)" % (tag, state)):
        say(s.driver("reason", url)[1])
        return None
    time.sleep(3)
    text, _ = bo.runScript(s, display, benv, wrappers, ["-context", url],
                           ["wait 8000", "poses info", "poses contacts 1", "quit"],
                           os.path.join(s.state, "png"), tag,
                           {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Poses"})
    con = re.findall(r"poses contacts 1: (.*)", text)
    say("    %s: poses contacts 1: %s" % (tag, con[0] if con else "absent"))
    return con[0] if con else None


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.environ.get(
        "ECCE_TEST_BUILD", os.path.join(REPO, "build-cmake")))
    ap.add_argument("--pdb", default=os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    for tool in ("vina", "Xvfb", "import"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    if not os.path.exists(args.pdb):
        harness.skip("the PDB entry %s is not here" % args.pdb)
    pdbqt = os.environ.get("ECCE_PDBQT") or os.path.join(build, "ecce-pdbqt")
    if not os.access(pdbqt, os.X_OK):
        harness.skip("ecce-pdbqt is not built in %s" % build)
    harness.prerequisites(build, ())
    for exe in bo.GUI + ("calced",):
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    os.environ["ECCE_PDBQT"] = pdbqt
    import xdisplay

    s = harness.Session(build, "vinasb", {"Vina": shutil.which("vina")},
                        local=True, keep=args.keep)
    for exe in bo.GUI + ("calced",):
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    gw = os.path.join(REPO, "packaging", "gateway")
    for entry in os.listdir(gw):
        if entry.startswith("ecce-"):
            harness.link(os.path.join(gw, entry), os.path.join(s.home, "bin", entry))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    work = os.path.join(s.state, "decks")
    rundir = os.path.join(s.state, "run")
    os.makedirs(work, exist_ok=True)
    os.makedirs(rundir, exist_ok=True)
    receptor = os.path.join(work, "1iep-a-receptor.pdb")
    with open(args.pdb) as src, open(receptor, "w") as out:
        out.writelines(l for l in src if l.startswith("ATOM") and l[21] == "A")
        out.write("END\n")

    display = None
    result = {}
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        for tag, fname in (("withh", "benzoate.sdf"), ("noh", "benzoate-noh.sdf")):
            result[tag] = dock(s, display, env, wrappers, work, rundir, receptor,
                               os.path.join(HERE, "fixtures", fname), tag)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()

    line = result.get("withh") or ""
    m = re.search(r"saltbridges=(\d+|unjudged)", line)
    check(bool(m) and m.group(1) not in ("unjudged", "0"),
          "ligand with hydrogens and bond orders: saltbridges >= 1 (%s)" % (m.group(1) if m else "absent"))
    check(re.search(r"(LYS|ARG)\d+\*?\+", line) is not None,
          "a Lys/Arg is marked + in the residues: " + line[-120:])
    # The ring interactions need the same bonds the charges came from, so with a
    # judged ligand they must be judged too, and benzoate's ring must be found
    # (#1369).  Whether this pose happens to stack is Vina's business, not ours.
    m = re.search(r"pistack=(\d+|unjudged) cationpi=(\d+|unjudged) halogen=(\d+|unjudged)", line)
    check(bool(m) and "unjudged" not in m.groups(),
          "a ligand with bonds has its ring interactions judged: " +
          (m.group(0) if m else "the fields are absent"))
    line = result.get("noh") or ""
    check("saltbridges=unjudged" in line and "the ligand has no hydrogens" in line,
          "the same ligand without hydrogens is unjudged, with the reason: " + line[-200:])
    say("FAILED: " + "; ".join(vv.failures) if vv.failures else "PASSED")
    return 1 if vv.failures else 0


if __name__ == "__main__":
    sys.exit(main())
