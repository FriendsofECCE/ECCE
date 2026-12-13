#!/usr/bin/env python3
"""A GROMACS Prepare task, then the tasks after it, through the real launch path.

Local data, no data server.  The tree's own binaries, never the real ~/.ECCE:

  * a GROMACS MD study with a Prepare and an Optimize task is made through
    Resource::createChild and Session::addMemberAsTarget (launchjob
    gromacsprepstudy); the Prepare's source structure is attached as its
    .gmxpdb and its recipe written as the editor will (the task model XML
    through md.gmxprep);
  * Prepare (pdb2gmx, editconf, solvate, genion) runs through the real
    Launch, gensub, eccejobmaster, eccejobstore and eccejobmonitor and ends
    Complete with the topology (.gmxtop), the structure (.gro), the
    restraints (posre.itp) and chemsys.pdb stored as its outputs;
  * Optimize then launches with nothing attached, finds the topology, the
    structure and posre.itp on the Prepare, and completes;
  * a Prepare that fails in its job (an ion name genion does not know) ends
    Failed with gmx's own words as the reason, and a PDB with a side chain cut
    short is reported at launch with pdb2gmx's message (Cancel stops it);
  * the Organizer's New menu (its test hook) makes the Prepare with the
    right application type;
  * a force field imported in the editor (a copy of a built-in under a new
    name, as a folder and as a zip) is chosen, staged with the Prepare as
    <name>.ff__SLASH__<file>.gmxff inputs, and the Prepare and the Optimize after it
    complete with it; folders and zips that are not usable are refused;
  * the editor (gmxprepare, private Xvfb, ECCE_TEST_MDED): a Prepare as New
    makes it is opened, the force field, water model, salt concentration and
    source PDB are set as a person would, Save stores the recipe and the
    model, the water models follow the force field, and a Launch of that
    task ends Complete; the Organizer names GMXPrepare for a GROMACS Prepare
    and MDPrepare for an NWChem one.

    tests/launch/gromacs_prepare_test.py [--build build-cmake] [--keep] [--png DIR]

Exit status 77 (CTest SKIP) without gmx or the built binaries;
ECCE_GROMACS_REQUIRE=1 turns the missing gmx into a failure.
"""

import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402

FIXTURES = os.path.join(REPO, "tests", "gromacs_md", "fixtures")
NA_UNK = os.path.join(FIXTURES, "na_unk.pdb")

failures = []


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def outputs(task_url):
    d = os.path.join(task_url.replace("file://", "").rstrip("/"), "Outputs")
    return sorted(os.listdir(d)) if os.path.isdir(d) else []


def last_run_file(rundir, name):
    found = sorted(glob.glob(os.path.join(rundir, "**", name), recursive=True),
                   key=os.path.getmtime)
    return found[-1] if found else None


def urls_of(out):
    return [l.rstrip("/") + "/" for l in out.splitlines()
            if l.startswith(("file://", "http://"))]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--png", help="where the editor's screenshot goes "
                    "(default: the test's state directory, with --keep)")
    ap.add_argument("--minff-only", action="store_true",
                    help="run only the MINFF section")
    ap.add_argument("--editor-only", action="store_true",
                    help="run only the editor section")
    ap.add_argument("--builder-save-only", action="store_true",
                    help="run only the Builder-save section")
    ap.add_argument("--builder-flow-only", action="store_true",
                    help="run only the Builder (Na ion) section")
    ap.add_argument("--clayff-only", action="store_true",
                    help="run only the ClayFF section")
    ap.add_argument("--ffimport-only", action="store_true",
                    help="run only the force-field Import section")
    ap.add_argument("--organizer-only", action="store_true",
                    help="run only the Organizer section")
    ap.add_argument("--ui-only", action="store_true",
                    help="run only the editor window section")
    ap.add_argument("--small-only", action="store_true",
                    help="run only the editor window at 1024x600 (#839)")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)

    gmx = shutil.which("gmx")
    if not gmx:
        if os.environ.get("ECCE_GROMACS_REQUIRE"):
            say("FAIL: gmx is not installed and ECCE_GROMACS_REQUIRE is set")
            return 1
        harness.skip("gmx is not installed")
    harness.prerequisites(build, ())

    #  ECCE_TEST_DAV=1: the same run against a data server, not a folder.
    local = not os.environ.get("ECCE_TEST_DAV")
    s = harness.Session(build, "gmxprep", {"GROMACS": gmx}, local=local,
                        keep=args.keep)
    s.registerMachine("localhost", "Shell", {"GROMACS": gmx})
    rundir = os.path.join(s.state, "run")
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1

        if args.minff_only:
            minff_section(s, build, rundir, args.png or os.path.join(s.state, "png"))
            failures.extend(gromacs_test_failures())
            return 1 if failures else 0

        if args.ui_only:
            ui_section(s, build, args.png or os.path.join(s.state, "png"))
            return 1 if failures else 0

        if args.small_only:
            small_screen_section(s, build, args.png or os.path.join(s.state, "png"))
            return 1 if failures else 0

        if args.clayff_only:
            clayff_section(s, build, os.path.join(s.state, "run-clayff"))
            failures.extend(gromacs_test_failures())
            return 1 if failures else 0

        if args.builder_save_only:
            builder_save_section(s, rundir)
            return 1 if failures else 0

        if args.builder_flow_only:
            builder_flow_section(s, build, rundir)
            return 1 if failures else 0

        if args.organizer_only:
            organizer_new(s, build, gmx)
            return 1 if failures else 0

        if args.ffimport_only:
            ffimport_section(s, build, rundir, gmx)
            failures.extend(gromacs_test_failures())
            return 1 if failures else 0

        if args.editor_only:
            editor_section(s, build, rundir, args.png or os.path.join(s.state, "png"))
            failures.extend(gromacs_test_failures())
            return 1 if failures else 0

        # ---- Prepare then Optimize --------------------------------------
        rc, out = s.driver("gromacsprepstudy", s.userUrl(), "trpcage",
                           os.path.join(FIXTURES, "1l2y.pdb"),
                           "ff=amber99sb-ildn", "water=tip3p", "conc=0.15")
        urls = urls_of(out)
        if not check(rc == 0 and len(urls) == 3,
                     "a study with a Prepare and an Optimize was made: %s"
                     % out.strip().replace("\n", " | ")[:300]):
            return 1
        study, prep, opt = urls
        for u in (prep, opt):
            rc, out = s.driver("mdsetup", u, "localhost", rundir, s.user())
            check(rc == 0, "launch settings stored for %s"
                  % u.rstrip("/").rsplit("/", 1)[-1])
        rc, out = s.driver("apptype", prep)
        check(out.split()[:2] == ["GROMACS", "ecceMdPrepare"],
              "the Prepare is a GROMACS ecceMdPrepare: %s" % out.strip())
        ptask = prep.replace("file://", "").rstrip("/")
        inputs = sorted(os.listdir(os.path.join(ptask, "Inputs")))
        say("  Prepare Inputs/: %s" % inputs)
        check("gromacs.gmxprep" in inputs and "1l2y.gmxpdb" in inputs,
              "the recipe and the source structure are stored as inputs")
        recipe = open(os.path.join(ptask, "Inputs", "gromacs.gmxprep")).read()
        check("FF=amber99sb-ildn" in recipe and "CONC=0.15" in recipe
              and "HIS=auto" in recipe,
              "md.gmxprep turned the task model into the recipe")

        say("running Prepare")
        rc, out = s.launch(prep)
        check(rc == 0, "Launch accepted the Prepare: %s"
              % out.strip().splitlines()[-3:])
        state = s.waitState(prep, 600)
        check(state in ("completed", "loaded"), "Prepare ran to %s" % state)
        outs = outputs(prep)
        say("  Prepare Outputs/: %s" % outs)
        check("ecceSession_ecceMdPrepare.gro" in outs or
              any(o.endswith(".gro") for o in outs),
              "the structure (.gro) was stored")
        check(any(o.endswith(".gmxtop") for o in outs),
              "the topology (.gmxtop) was stored")
        check("posre.itp" in outs, "posre.itp was stored")
        check("chemsys.pdb" in outs, "chemsys.pdb was stored")
        top = [o for o in outs if o.endswith(".gmxtop")]
        if top:
            text = open(os.path.join(ptask, "Outputs", top[0])).read()
            check("[ molecules ]" in text and "SOL" in text and "Protein" in text,
                  "the topology lists the protein and the solvent")

        rc, stored = s.driver("progress", prep)
        say("  stored progress: %s" % stored.strip().replace("\n", " | ")[:400])
        check(re.search(r"^prepare point=4/4 .*tool=genion", stored, re.M)
              and "done=yes" in stored and re.search(r"atoms=\d+", stored)
              and "box=dodecahedron" in stored and "pos=" in stored,
              "the stored progress has the Prepare's step 4/4 and its result")
        props = s.props(prep)
        say("  Prepare properties: %s" % props)
        want = ["NATOMS", "NRESIDUES", "NWATERS", "NIONSPOS", "NIONSNEG",
                "SYSCHARGE0", "SYSCHARGE", "BOXA", "BOXB", "BOXC", "BOXALPHA",
                "BOXBETA", "BOXGAMMA"]
        check(all(k in props for k in want),
              "the Prepare stored its system as properties: missing %s"
              % [k for k in want if k not in props])
        logf = [o for o in outs if o.endswith(".gmxlog")]
        if logf:
            log = open(os.path.join(ptask, "Outputs", logf[0])).read()
            # the job log is appended to the output, so the steps appear twice
            check(set(re.findall(r"^ECCE-PREPARE step (\d)/4 ", log, re.M))
                  == {"1", "2", "3", "4"} and "ECCE-PREPARE done" in log,
                  "the output file announces four steps and the end")

        say("running Optimize with nothing attached")
        otask = opt.replace("file://", "").rstrip("/")
        check(not os.path.isdir(os.path.join(otask, "Inputs")) or
              not [f for f in os.listdir(os.path.join(otask, "Inputs"))
                   if f.endswith((".gmxtop", ".gro", ".itp"))],
              "the Optimize has no topology, structure or include attached")
        rc, out = s.launch(opt)
        check(rc == 0, "Launch accepted the Optimize: %s"
              % out.strip().splitlines()[-3:])
        state = s.waitState(opt, 900)
        check(state in ("completed", "loaded"), "Optimize ran to %s" % state)
        r = last_run_file(rundir, "topol.top")
        d = os.path.dirname(r) if r else None
        if d and os.path.exists(os.path.join(d, "conf.gro")):
            check(os.path.exists(os.path.join(d, "posre.itp")),
                  "posre.itp was staged in the Optimize's run directory")
            conf = os.path.join(d, "conf.gro")
            prepgro = [o for o in outs if o.endswith(".gro")]
            check(prepgro and open(conf).read() == open(
                os.path.join(ptask, "Outputs", prepgro[0])).read(),
                "the Optimize started from the Prepare's structure")
        else:
            check(False, "the Optimize's run directory has topol.top and conf.gro")
        props = s.props(opt)
        check("TE" in props, "the Optimize stored its energies: %s" % props)

        # ---- failures ----------------------------------------------------
        # more salt than the box has water for: genion, the last step, refuses it
        rc, out = s.driver("gromacsprepstudy", s.userUrl(), "saltbox",
                           os.path.join(FIXTURES, "1l2y.pdb"), "conc=300")
        bad = urls_of(out)
        if check(rc == 0 and len(bad) == 3, "a second study was made"):
            s.driver("mdsetup", bad[1], "localhost", rundir, s.user())
            rc, out = s.launch(bad[1])
            check(rc == 0, "Launch accepted it (pdb2gmx is fine with this PDB)")
            state = s.waitState(bad[1], 300)
            check(state in ("unsuccessful", "failed"),
                  "a Prepare whose last step fails ends %s" % state)
            rc, out = s.driver("reason", bad[1])
            reason = out.strip().splitlines()[0] if out.strip() else ""
            say("  reason: %s" % reason[:300])
            check("Fatal error" in reason or "solvent" in reason.lower(),
                  "the reason is gmx's own words, not a bare 'failed'")

        rc, out = s.driver("gromacsprepstudy", s.userUrl(), "broken",
                           os.path.join(FIXTURES, "1l2y_broken.pdb"))
        brk = urls_of(out)
        if check(rc == 0 and len(brk) == 3, "a study on a broken PDB was made"):
            s.driver("mdsetup", brk[1], "localhost", rundir, s.user())
            rc, out = s.driver("launch", brk[1], extra={"LAUNCHJOB_WARNING": "cancel"})
            check(rc != 0 and ("missing" in out and "TRP" in out),
                  "a side chain cut short is reported at launch with pdb2gmx's "
                  "message: %s" % re.sub(r"\s+", " ", out.strip())[-200:])

        builder_save_section(s, rundir)

        # ---- the Organizer's New menu -----------------------------------
        organizer_new(s, build, gmx)

        # ---- the editor ---------------------------------------------------
        editor_section(s, build, rundir, args.png or os.path.join(s.state, "png"))
        ui_section(s, build, args.png or os.path.join(s.state, "png"))
        small_screen_section(s, build, args.png or os.path.join(s.state, "png"))
        minff_section(s, build, rundir, args.png or os.path.join(s.state, "png"))
        clayff_section(s, build, os.path.join(s.state, "run-clayff"))
        ffimport_section(s, build, rundir, gmx)
        failures.extend(gromacs_test_failures())
    finally:
        leftovers = s.stop()
        if leftovers:
            say("left running: %s" % leftovers)

    say("%d failure(s)" % len(failures))
    return 1 if failures else 0


def builder_save_section(s, rundir):
    """A structure the Builder saved once is the Prepare's source (G-g).

    The first Builder save is stored as the task's original fragment only;
    Launch used to look for the input fragment and refused the launch.
    """
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "bldsave",
                       os.path.join(FIXTURES, "1l2y.pdb"),
                       "frag=" + os.path.join(FIXTURES, "1l2y.pdb"))
    urls = urls_of(out)
    if not check(rc == 0 and len(urls) == 3, "a study whose Prepare has one Builder save: %s"
                 % out.strip().replace("\n", " | ")[:300]):
        return
    prep = urls[1]
    ptask = prep.replace("file://", "").rstrip("/")
    s.driver("mdsetup", prep, "localhost", rundir, s.user())
    rc, out = s.launch(prep)
    check(rc == 0, "Launch finds the structure of a Prepare saved once in the Builder: %s"
          % re.sub(r"\s+", " ", out.strip())[-200:])
    state = s.waitState(prep, 600)
    check(state in ("completed", "loaded"), "that Prepare ran to %s" % state)

    # nothing at all: the message says what to do
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "nostruct",
                       os.path.join(FIXTURES, "1l2y.pdb"), "frag=-")
    urls = urls_of(out)
    if check(rc == 0 and len(urls) == 3, "a study with an empty Prepare"):
        s.driver("mdsetup", urls[1], "localhost", rundir, s.user())
        rc, out = s.driver("launch", urls[1], extra={"LAUNCHJOB_WARNING": "cancel"})
        text = re.sub(r"\s+", " ", out)
        check(rc != 0 and "has no structure" in text and "Builder" in text,
              "a Prepare with no structure is refused and told what to do: %s" % text[-200:])


def run_builder(s, build, display, ctx, script, tag):
    """The real Builder on a task, driven by ECCE_BUILDER_SCRIPT; its stderr."""
    harness.link(os.path.join(build, "builder"), os.path.join(s.home, "bin", "builder"))
    gw = os.path.join(REPO, "packaging", "gateway")
    for name in os.listdir(gw):
        if name.startswith("ecce-"):
            harness.link(os.path.join(gw, name), os.path.join(s.home, "bin", name))
    wrappers = os.path.join(s.state, "wrappers-bld")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    path = os.path.join(s.state, tag + ".script")
    with open(path, "w") as h:
        h.write("\n".join(script) + "\n")
    env = s.env({"DISPLAY": display.name, "ECCE_BUILDER_SCRIPT": path,
                 "ECCE_FEEDBACK_STDERR": "1",
                 "PATH": wrappers + os.pathsep + s.env()["PATH"]})
    r = subprocess.run([os.path.join(wrappers, "ecce-builder"), "-context", ctx],
                       env=env, cwd=os.path.join(s.home, "bin"),
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=240)
    log = r.stdout.decode("utf-8", "replace")
    open(os.path.join(s.state, tag + ".log"), "w").write(log)
    return log


def builder_flow_section(s, build, rundir):
    """One Na drawn in the Builder, residue renamed in the Residue Table,
    saved once; then the Prepare as the editor leaves it (G-b, G-d, G-h)."""
    if not shutil.which("Xvfb") or not os.access(os.path.join(build, "builder"), os.X_OK):
        say("  (no Xvfb or no builder: the Builder is not checked)")
        return
    import xdisplay
    if not s.services(True):
        check(False, "services came up for the Builder")
        return
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "naion",
                       os.path.join(FIXTURES, "1l2y.pdb"), "frag=-",
                       "ff=amber99sb-ildn", "water=tip3p", "box=cubic",
                       "dist=1.0", "conc=0")
    urls = urls_of(out)
    if not check(rc == 0 and len(urls) == 3, "a study with an empty Prepare"):
        return
    study, prep, opt = urls
    for u in (prep, opt):
        s.driver("mdsetup", u, "localhost", rundir, s.user())
    with xdisplay.Display() as display:
        log = run_builder(s, build, display, prep, [
            "wait 5000", "add Na Terminal 0 0 0", "save", "wait 3000",
            "panel Residue Table", "wait 1500", "residues",
            "cell residue 0 2 ZZ esc", "cell residue 0 2 NA enter", "residues",
            "panel Atom Table", "wait 1500", "cell atom 0 2 0.5 enter",
            "cell atom 0 2 7 esc", "savestate", "save",
            "wait 3000", "quit"], "naion")
    say("  " + "\n  ".join(l for l in log.splitlines()
                           if "residues=" in l or "cell " in l))
    ptask = prep.replace("file://", "").rstrip("/")
    names = [n.strip() for n in re.findall(r"BUILDER: residues=(.*)", log)]
    def cell(what):
        m = re.search(r"cell %s: value=\[(.*?)\] editing=(\w+)" % what, log)
        return m.groups() if m else None
    check(cell("residue 0 2 NA enter") == ("NA", "no"),
          "Enter commits a Residue Table edit and closes the editor: %s"
          % (cell("residue 0 2 NA enter"),))
    check(cell("residue 0 2 ZZ esc")[0].strip() == "UNK",
          "Esc cancels a Residue Table edit: %s" % (cell("residue 0 2 ZZ esc"),))
    check(cell("atom 0 2 0.5 enter") == ("0.5", "no") and
          cell("atom 0 2 7 esc")[0] == "0.5",
          "Enter commits and Esc cancels in the Atom Table: %s, %s"
          % (cell("atom 0 2 0.5 enter"), cell("atom 0 2 7 esc")))
    check(names[:2] == ["UNK", "NA"],
          "the table showed the saved UNK residue and the edit reached the structure: %s" % names)
    st = re.findall(r"BUILDER: dirty=(\d) save_enabled=(\d)", log)
    check(st and st[-1] == ("1", "1"), "the rename marks the structure unsaved: %s" % st)
    pdbs = sorted(glob.glob(os.path.join(ptask, "Parameters", "*.pdb")),
                  key=os.path.getmtime)
    texts = [open(f).read() for f in pdbs]
    say("  stored: %s" % [os.path.basename(f) for f in pdbs])
    check(len(texts) == 2 and " UNK " in texts[0] and " NA " in texts[1]
          and " UNK " not in texts[1],
          "the second save stored residue NA (first save kept UNK)")
    # closing the Builder ended the session; start it again
    if not s.services(True):
        check(False, "services came up again after the Builder")
        return
    # R1: a bare atom, nothing saved yet: the Residue Table is not greyed out
    # and opening it gives the atom a residue to name
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "naion2",
                       os.path.join(FIXTURES, "1l2y.pdb"), "frag=-",
                       "ff=amber99sb-ildn", "water=tip3p", "box=cubic",
                       "dist=1.0", "conc=0")
    urls2 = urls_of(out)
    if check(rc == 0 and len(urls2) == 3, "a second study with an empty Prepare"):
        with xdisplay.Display() as display2:
            log2 = run_builder(s, build, display2, urls2[1], [
                "wait 5000", "add Na Terminal 0 0 0",
                "menustate Residue Table", "residues",
                "panel Residue Table", "wait 1500", "residues",
                "cell residue 0 2 NA enter", "residues", "savestate",
                "save", "wait 3000", "quit"], "naion2")
        check("BUILDER: menu Residue Table enabled=1" in log2,
              "the Residue Table menu item is enabled for a bare atom")
        res2 = [n.strip() for n in re.findall(r"BUILDER: residues=(.*)", log2)]
        check(res2 == ["", "UNK", "NA"],
              "opening the table gives the atom a default residue, which is renamed: %s" % res2)
        pd = sorted(glob.glob(os.path.join(urls2[1].replace("file://", "").rstrip("/"),
                                           "Parameters", "*.pdb")), key=os.path.getmtime)
        check(pd and " NA " in open(pd[-1]).read(), "and the saved structure holds residue NA")
        # closing that Builder ended the session too
        if not s.services(True):
            check(False, "services came up again after the second Builder")
            return
    prepare_then_optimize(s, rundir, prep, opt, "Na+ in water", charged=False)

    # the same ion left UNK by the Builder (no Residue Table edit): the job names it
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "naunk",
                       os.path.join(FIXTURES, "1l2y.pdb"), "frag=" + NA_UNK,
                       "box=cubic", "dist=1.0", "conc=0")
    urls = urls_of(out)
    if check(rc == 0 and len(urls) == 3, "a study with a lone UNK Na as the Builder saves it"):
        for u in urls[1:]:
            s.driver("mdsetup", u, "localhost", rundir, s.user())
        prepare_then_optimize(s, rundir, urls[1], urls[2], "UNK Na+ in water", charged=False)

    # "Neutralise" unticked: the +1 stays, and the Optimize launches without
    # the Launch-check dialog (LAUNCHJOB_WARNING=cancel would make it fail)
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "naoff", os.path.join(FIXTURES, "1l2y.pdb"),
                       "frag=" + NA_UNK, "box=cubic", "dist=1.0", "conc=0", "neut=0")
    urls = urls_of(out)
    if check(rc == 0 and len(urls) == 3, "a study with Neutralise unticked"):
        for u in urls[1:]:
            s.driver("mdsetup", u, "localhost", rundir, s.user())
        prepare_then_optimize(s, rundir, urls[1], urls[2], "Na+ unneutralised", charged=True)


def prepare_then_optimize(s, rundir, prep, opt, what, charged):
    """Launch the Prepare, check its system, then the Optimize after it."""
    rc, out = s.launch(prep)
    check(rc == 0, "%s: Launch accepted the Prepare: %s" % (what, re.sub(r"\s+", " ", out.strip())[-150:]))
    state = s.waitState(prep, 600)
    check(state in ("completed", "loaded"), "%s: Prepare ran to %s" % (what, state))
    ptask = prep.replace("file://", "").rstrip("/")
    top = [o for o in outputs(prep) if o.endswith(".gmxtop")]
    mol = open(os.path.join(ptask, "Outputs", top[0])).read() if top else ""
    mols = [l.split()[0] for l in mol.split("[ molecules ]")[-1].splitlines()
            if l.strip() and not l.lstrip().startswith(";")]
    say("  %s: molecules %s" % (what, " ".join(mols[:12])))
    check(("NA" in mols or "Ion" in mols) and "SOL" in mols and ("CL" in mols) == (not charged),
          "%s: the system holds Na+ and water%s" % (what, "" if charged else " and the Cl- that neutralises it"))
    rc, stored = s.driver("progress", prep)
    m = re.search(r"charge0=(\S+) charge1=(\S+)", stored)
    say("  %s: net charge before/after ions %s" % (what, m.groups() if m else stored.strip()[:200]))
    want = "1" if charged else "0"
    check(m is not None and float(m.group(2)) == (1.0 if charged else 0.0),
          "%s: the stored net charge after the ions is %s" % (what, want))
    rc, out = s.driver("launch", opt, extra={"LAUNCHJOB_WARNING": "cancel"})
    check(rc == 0, "%s: Launch accepted the Optimize without a dialog: %s"
          % (what, re.sub(r"\s+", " ", out.strip())[-150:]))
    state = s.waitState(opt, 900)
    check(state in ("completed", "loaded"), "%s: Optimize ran to %s" % (what, state))


def editor_section(s, build, rundir, png):
    """gmxprepare through ECCE_TEST_MDED, then Launch of what it saved."""
    if not shutil.which("Xvfb"):
        say("  (no Xvfb: the editor is not checked)")
        return
    for exe in ("gmxprepare", "organizer"):
        if not os.access(os.path.join(build, exe), os.X_OK):
            say("  (%s is not built: the editor is not checked)" % exe)
            return
    import xdisplay
    import gromacs_test
    from md_editors_test import summary
    for exe in ("gmxprepare", "organizer"):
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    gw = os.path.join(REPO, "packaging", "gateway")
    for name in os.listdir(gw):
        if name.startswith("ecce-"):
            harness.link(os.path.join(gw, name), os.path.join(s.home, "bin", name))
    wrappers = os.path.join(s.state, "wrappers-ed")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    os.makedirs(png, exist_ok=True)

    # closing the Organizer above ended the session; start it again
    if not s.services(True):
        check(False, "services came up again")
        return

    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "edprep",
                       os.path.join(FIXTURES, "1l2y.pdb"), "bare")
    urls = urls_of(out)
    if not check(rc == 0 and len(urls) == 3, "a study with a bare Prepare was made: %s"
                 % out.strip().replace("\n", " | ")[:300]):
        return
    prep = urls[1]
    ptask = prep.replace("file://", "").rstrip("/")
    check(not os.path.isdir(os.path.join(ptask, "Inputs")) or not os.listdir(
        os.path.join(ptask, "Inputs")), "the new Prepare has no inputs yet")
    rc, out = s.driver("nwchemmdstudy", s.userUrl(), "edprepnw")
    nw = [u.rstrip("/") + "/" for u in urls_of(out) if u.rstrip("/").endswith("/prepare")]

    with xdisplay.Display() as display:
        cmddir = os.path.join(s.state, "mded")
        os.makedirs(cmddir, exist_ok=True)
        genv = s.env({"DISPLAY": display.name, "ECCE_TEST_MDED": cmddir,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        ed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                                 "gmxprepare", "GMXPrepare")
        try:
            if ed.up():
                check(ed.cmd("open " + prep) == "ok", "the Prepare opens in gmxprepare")
                check(ed.cmd("title") == "ECCE GROMACS MD Prepare",
                      "the title: %s" % ed.cmd("title"))
                check(ed.cmd("tabs") == "System", "one page: %s" % ed.cmd("tabs"))
                recipe = ed.cmd("recipe")
                check("FF=amber99sb-ildn" in recipe and "WATER=tip3p" in recipe
                      and "MERGE=1" in recipe and "CONC=0.15" in recipe,
                      "opening a new Prepare stores the default recipe: %s" % recipe)
                fields = ed.cmd("fields")
                check("structure=builder" in fields and "waters=tip3p,tip4p,tip4pew,tip5p,spc,spce " in fields,
                      "the defaults and the AMBER water models: %s" % fields)

                # G3: Verify shows what the job will run
                ver = ed.cmd("verify")
                check("gmx pdb2gmx -f <structure.pdb> -ff amber99sb-ildn -water tip3p -ignh -merge all" in ver
                      and "gmx editconf -f step1.gro -o step2.gro -c -bt dodecahedron -d 1" in ver
                      and "gmx solvate -cp step2.gro -cs spc216.gro" in ver
                      and "-pname NA -pq 1 -nname CL -neutral -conc 0.15" in ver
                      and "rcoulomb = 1.0" in ver and "Force field: amber99sb-ildn" in ver
                      and "Box:         dodecahedron, 1 nm from the solute" in ver,
                      "Verify lists the protein Prepare's commands and ions.mdp: %s" % ver)
                sz = [int(x) for x in re.findall(r"\d+", ed.cmd("size"))]
                check(len(sz) == 6 and sz[0] <= 1000 and sz[1] <= 960,
                      "the editor opens within the screen: %s" % sz)

                # the water models follow the force field
                check(ed.cmd("set ff oplsaa") == "ok", "OPLS-AA chosen")
                fields = ed.cmd("fields")
                check("waters=tip4p,tip4pew,tip3p,tip5p,tip5pe,spc,spce " in fields
                      and "water=tip3p" in fields,
                      "OPLS-AA offers its own water models and keeps TIP3P: %s" % fields)
                check(ed.cmd("set ff gromos54a7") == "ok", "GROMOS chosen")
                fields = ed.cmd("fields")
                check("waters=spc,spce " in fields and "water=spc " in fields,
                      "GROMOS offers SPC and SPC/E, SPC chosen: %s" % fields)
                check(ed.cmd("set water tip3p").startswith("refused"),
                      "TIP3P is refused for GROMOS")
                check(ed.cmd("set ff amber99sb-ildn") == "ok", "AMBER99SB-ILDN chosen")
                check(ed.cmd("set water tip3p") == "ok", "TIP3P chosen")

                # a bad number is not saved
                ed.cmd("set conc abc")
                ed.cmd("save")
                check("CONC=0.15" in ed.cmd("recipe"),
                      "a concentration that is not a number is not saved")
                check(ed.cmd("set conc 0.15") == "ok", "0.15 mol/L set")
                check(ed.cmd("set structure " + os.path.join(FIXTURES, "1l2y.pdb")) == "ok",
                      "a PDB file chosen as the structure")
                check("structure=1l2y.gmxpdb" in ed.cmd("fields"), "the editor shows it")
                natoms = sum(1 for l in open(os.path.join(FIXTURES, "1l2y.pdb"))
                             if l.startswith(("ATOM", "HETATM")))
                check(ed.cmd("structureatoms") == str(natoms),
                      "the PDB is also the task's structure (what the Builder opens): "
                      "%s of %d atoms" % (ed.cmd("structureatoms"), natoms))
                check(ed.cmd("launch") == "enabled",
                      "Launch is enabled before any Save once the setup is complete: "
                      + ed.cmd("launch"))
                # off-centre placement: Verify shows it, a bad value is refused
                check(ed.cmd("set center 2,2 5") == "ok", "solute centre 2 2 5 set")
                ver = ed.cmd("verify")
                check("-c -center 2 2 5 -bt dodecahedron -d 1" in ver
                      and "solute centred at 2 2 5 nm" in ver,
                      "Verify shows editconf -center: %s" % ver)
                check(ed.cmd("set center 1 2").startswith("refused"),
                      "two numbers are not a centre")
                shot = os.path.join(png, "gmxprepare-center.png")
                ed.cmd("set center 2 2 5")
                check(ed.cmd("snap " + shot) == "saved" and os.path.exists(shot),
                      "window shot: %s" % shot)
                ed.cmd("save")
                check("CENTER=2 2 5" in ed.cmd("recipe"), "Save stored CENTER=2 2 5")
                # an explicit box size replaces the distance; a solute that
                # reaches past it is a warning, not a refusal
                check(ed.cmd("set size 6 6 12") == "ok", "box size 6 6 12 set")
                ver = ed.cmd("verify")
                check("-c -center 2 2 5 -bt triclinic -box 6 6 12" in ver
                      and "rectangular, 6 6 12 nm" in ver,
                      "Verify shows editconf -box: %s" % ver)
                check("sizewarning=0" in ed.cmd("fields"), "the solute fits in 6 6 12")
                check(ed.cmd("set size 6 6 3") == "ok", "box size 6 6 3 set")
                check("sizewarning=1" in ed.cmd("fields"),
                      "a centre at z 5 in a 3 nm box is warned about")
                check(ed.cmd("set size 6 0 3").startswith("refused"),
                      "a zero length is not a box size")
                ed.cmd("set size 6 6 12")
                ed.cmd("save")
                check("SIZE=6 6 12" in ed.cmd("recipe"), "Save stored SIZE=6 6 12")
                check(ed.cmd("set size -") == "ok", "box size cleared")
                check(ed.cmd("set center -") == "ok", "centre cleared")
                shot = os.path.join(png, "gmxprepare.png")
                check(ed.cmd("snap " + shot) == "saved" and os.path.exists(shot),
                      "window shot: %s" % shot)
                ed.cmd("save")
                recipe = ed.cmd("recipe")
                check("FF=amber99sb-ildn" in recipe and "WATER=tip3p" in recipe
                      and "CONC=0.15" in recipe and "BOX=dodecahedron" in recipe,
                      "Save stored the recipe: %s" % recipe)
                model = ed.cmd("model")
                check("<ForceField>amber99sb-ildn</ForceField>" in model
                      and "<WaterModel>tip3p</WaterModel>" in model,
                      "and the model: %s" % model[:200])
                inputs = sorted(os.listdir(os.path.join(ptask, "Inputs")))
                check("1l2y.gmxpdb" in inputs and "gromacs.gmxprep" in inputs,
                      "the task holds the source PDB and the recipe: %s" % inputs)
                check(ed.proc.poll() is None, "gmxprepare is still up")

                # the editor stays open: closing the last window of a session
                # ends the session, and with it the broker the job needs
                rc, out = s.driver("mdsetup", prep, "localhost", rundir, s.user())
                check(rc == 0, "launch settings stored for the edited Prepare")
                rc, out = s.launch(prep)
                check(rc == 0, "Launch accepted the edited Prepare: %s"
                      % out.strip().splitlines()[-3:])
                state = s.waitState(prep, 600)
                check(state in ("completed", "loaded"),
                      "the edited Prepare ran to %s" % state)
                outs = outputs(prep)
                check(any(o.endswith(".gmxtop") for o in outs) and
                      any(o.endswith(".gro") for o in outs),
                      "with its topology and structure")
                check(ed.proc.poll() is None, "gmxprepare is still up after the run")
                viewer_section(s, build, display, genv, wrappers, prep, png)
        finally:
            ed.close()

        # the Organizer opens the right editor for each code's Prepare
        if nw:
            answers, menus = summary(s, display, genv, wrappers, [prep, nw[0]], png)
            for url, want, other in ((prep, "GROMACS MD Prepare", "NWChem MD Prepare"),
                                     (nw[0], "NWChem MD Prepare", "GROMACS MD Prepare")):
                tools = re.findall(r"tool=(.*?)(?= tool=|$)", answers.get(url, ""))
                check(want in tools and other not in tools,
                      "the Organizer's button for %s: %s" % (want, tools))
                items = re.findall(r"item=(.*?)(?= item=|$)", menus.get(url, ""))
                check(any(i.startswith(want) for i in items) and
                      not any(i.startswith(other) for i in items),
                      "the Tools menu for %s: %s" % (want, items))


def viewer_section(s, build, display, genv, wrappers, prep, png):
    """The finished Prepare in the Builder (the Viewer): structure and cell."""
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        say("  (builder is not built: the Viewer is not checked)")
        return
    harness.link(os.path.join(build, "builder"), os.path.join(s.home, "bin", "builder"))
    out = os.path.join(s.state, "viewer")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    shot = os.path.join(png, "prepare-viewer.png")
    shot_cell = os.path.join(png, "prepare-viewer-cell.png")
    shot_props = os.path.join(png, "prepare-viewer-properties.png")
    scene = os.path.join(out, "scene")
    with open(scene, "w") as h:
        h.write("\n".join(["background 1 1 1", "viewall", "xshot " + shot,
                           "fragdump before", "pbcopen", "viewall",
                           "xshot " + shot_cell, "fragdump after", "columntab 1",
                           "xshot " + shot_props, ""]))
    env = dict(genv, ECCE_VIEWER_SCENE=scene, ECCE_VIEWER_SCENE_OUT=out,
               ECCE_PANEL_FULLSCREEN="1")
    log = os.path.join(s.state, "viewer.log")
    proc = subprocess.Popen(
        [os.path.join(wrappers, "ecce-builder"), "-context", prep], env=env,
        cwd=os.path.join(s.home, "bin"), stdout=open(log, "w"),
        stderr=subprocess.STDOUT, start_new_session=True)
    try:
        end = time.time() + 180
        while time.time() < end and not os.path.exists(shot_props):
            if proc.poll() is not None:
                break
            time.sleep(1)
        time.sleep(2)
    finally:
        import gromacs_test
        gromacs_test.stop(proc)
    for name in ("before", "after"):
        f = os.path.join(out, name + ".txt")
        text = open(f).read() if os.path.exists(f) else ""
        say("  viewer %s: %s" % (name, " | ".join(text.splitlines()[:8])))
    if shutil.which("import"):
        check(os.path.exists(shot) and os.path.exists(shot_cell),
              "the Viewer's screenshots were taken")
    else:
        say("  (ImageMagick import not installed: the screenshots are not checked)")
    before = open(os.path.join(out, "before.txt")).read() \
        if os.path.exists(os.path.join(out, "before.txt")) else ""
    m = re.search(r"^atoms (\d+)$", before, re.M)
    check(m is not None and int(m.group(1)) > 3000,
          "the Viewer shows the solvated system (thousands of atoms)")
    check("lattice 1" in before, "the structure carries the box as its cell")
    # G4: opened in the Viewer the box is drawn, with no panel opened by hand
    check("latticeshown 1" in before, "the Viewer draws the box when it opens")
    # the cell against gmx's own box line of the .gro the Prepare stored
    gro = [o for o in outputs(prep) if o.endswith(".gro")]
    vec = [[float(x) * 0.1 for x in l.split()[1:4]]
           for l in before.splitlines() if l.startswith("vector ")]
    if gro and len(vec) == 3:
        box = [float(x) for x in open(os.path.join(
            prep.replace("file://", "").rstrip("/"), "Outputs",
            gro[0])).read().split("\n")[-2].split()]
        v = [[box[0], box[3], box[4]], [box[5], box[1], box[6]],
             [box[7], box[8], box[2]]]
        off = max(abs(vec[i][k] - v[i][k]) for i in range(3) for k in range(3))
        check(off < 0.002, "the cell vectors are the .gro box's (largest "
              "difference %.4f nm)" % off)


def gromacs_test_failures():
    import gromacs_test
    return gromacs_test.failures


def organizer_new(s, build, gmx):
    """File > New > GROMACS MD Prepare, through the Organizer's test hook."""
    for tool in ("Xvfb",):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            say("  (no %s: the Organizer's New menu is not checked)" % tool)
            return
    if not os.access(os.path.join(build, "organizer"), os.X_OK):
        say("  (organizer is not built: the New menu is not checked)")
        return
    import xdisplay
    harness.link(os.path.join(build, "organizer"),
                 os.path.join(s.home, "bin", "organizer"))
    gw = os.path.join(REPO, "packaging", "gateway")
    for name in os.listdir(gw):
        if name.startswith("ecce-"):
            harness.link(os.path.join(gw, name), os.path.join(s.home, "bin", name))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)

    rc, out = s.driver("gromacsstudy", s.userUrl(), "menu")
    urls = urls_of(out)
    if not check(rc == 0 and urls, "a project to make the study in"):
        return
    proj = urls[0].rsplit("/", 2)[0] + "/"
    # a study with tasks already has its own; make an empty one with the hook
    cmds = os.path.join(s.state, "organizer-commands")
    open(cmds, "w").close()
    log = os.path.join(s.state, "organizer.log")
    with xdisplay.Display() as display:
        env = s.env({"DISPLAY": display.name, "ECCE_TEST_ORGANIZER": cmds,
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        proc = subprocess.Popen(
            [os.path.join(wrappers, "ecce-organizer")]
            + ([] if s.local else ["-pipe", s.authFile()]), env=env,
            cwd=os.path.join(s.home, "bin"), stdout=open(log, "w"),
            stderr=subprocess.STDOUT, start_new_session=True)

        def send(line, timeout=120):
            with open(cmds, "a") as h:
                h.write(line + "\n")
            want = "ECCE_TEST_ORGANIZER: %s: " % line
            end = time.time() + timeout
            while time.time() < end:
                if proc.poll() is not None:
                    return "the Organizer ended (%s)" % proc.returncode
                for t in open(log, errors="replace").read().splitlines():
                    if t.startswith(want):
                        return t[len(want):]
                time.sleep(0.5)
            return "no answer"

        try:
            # selecting each task builds its summary panel from the tool
            # views of its content type (an Equilibrate had none: SIGSEGV)
            for u in urls[1:]:
                ans = send("summary " + u)
                check(ans.startswith("ok") and proc.poll() is None,
                      "the Organizer shows the %s task: %s"
                      % (u.rstrip("/").rsplit("/", 1)[-1], ans[:60]))
            ans = send("new %s gromacs_md_study" % proj)
            check(ans == "ok", "Organizer New: a GROMACS MD Study: %s" % ans)
            def where(u):
                """The folder behind a task URL: local data, or the data
                server's document root."""
                if u.startswith("file://"):
                    return u[len("file://"):].rstrip("/")
                import fixture
                return os.path.join(fixture.stateDir(), "htdocs",
                                    u.split("/", 3)[3].rstrip("/"))

            pdir = where(proj)
            before = set(["menu", ".DAV"])
            new_study = None
            for x in sorted(os.listdir(pdir)):
                full = os.path.join(pdir, x)
                if x not in before and os.path.isdir(full) and \
                        not any(os.path.isdir(os.path.join(full, y)) for y in os.listdir(full) if not y.startswith(".")):
                    new_study = proj.rstrip("/") + "/" + x
            say("  project holds: %s -> new study %s" % (os.listdir(pdir), new_study))
            if check(new_study, "the study made by the hook was found"):
                ans = send("new %s gromacs_md_prepare" % new_study)
                check(ans == "ok", "Organizer New: a GROMACS MD Prepare in the study: %s" % ans)
                made = [x for x in os.listdir(where(new_study)) if not x.startswith(".")
                        and os.path.isdir(os.path.join(where(new_study), x))]
                say("  study holds: %s" % made)
                prep = [m for m in made if "repare" in m]
                if check(prep, "the Prepare was created in the study"):
                    rc, out = s.driver("apptype", "%s/%s" % (new_study, prep[0]))
                    check(out.split()[:2] == ["GROMACS", "ecceMdPrepare"],
                          "with the GROMACS application type: %s" % out.strip())
                    fresh_prepare_in_editor(s, build, display, wrappers, "%s/%s" % (new_study, prep[0]))
        finally:
            for sig in (15, 9):
                try:
                    os.killpg(proc.pid, sig)
                    proc.wait(timeout=10)
                    break
                except Exception:
                    pass


def fresh_prepare_in_editor(s, build, display, wrappers, url):
    """A Prepare made by Organizer New, opened for the first time, shows the
    model's defaults: the Repeat field as '1 1 1', spaces kept."""
    import gromacs_test
    harness.link(os.path.join(build, "gmxprepare"), os.path.join(s.home, "bin", "gmxprepare"))
    cmddir = os.path.join(s.state, "mded-fresh")
    os.makedirs(cmddir, exist_ok=True)
    genv = s.env({"DISPLAY": display.name, "ECCE_TEST_MDED": cmddir,
                  "PATH": wrappers + os.pathsep + s.env()["PATH"]})
    #  The desktop font of GNOME: its narrow spaces made "1 1 1" read "111".
    cfg = os.path.join(s.state, "xdg", "gtk-3.0")
    os.makedirs(cfg, exist_ok=True)
    with open(os.path.join(cfg, "settings.ini"), "w") as h:
        h.write("[Settings]\ngtk-font-name=%s\n"
                % os.environ.get("ECCE_TEST_GTK_FONT", "Cantarell 11"))
    genv["XDG_CONFIG_HOME"] = os.path.join(s.state, "xdg")
    ed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                             "gmxprepare", "GMXPrepare")
    try:
        if not ed.up():
            check(False, "the editor starts for a fresh Prepare")
            return
        check(ed.cmd("open " + url) == "ok", "a fresh Prepare opens in gmxprepare")
        f = ed.cmd("fields")
        say("  fresh fields: %s" % f)
        shown = f.split("repshown=")[-1].split(" repfields")[0]
        check(shown == "1 1 1", "the fresh Repeat is '1 1 1': %r" % shown)
        check("repfields=1|1|1 " in f + " ",
              "shown in three fields of their own: %s" % f.split("repfields=")[-1][:12])
        ed.cmd("set source minff")
        f = ed.cmd("fields")
        shown = f.split("repshown=")[-1].split(" repfields")[0]
        check(shown == "1 1 1", "and after choosing Mineral: %r" % shown)
        ed.cmd("snap " + os.path.join(s.state, "fresh-minff.png"))
    finally:
        ed.close()


def ui_section(s, build, png):
    """The editor's window and labels (P1-P4, P6): sized to its content at
    1920x1080 so nothing scrolls, the Source and box names, the Repeat field,
    the unit cells that ship, and Verify's two panes."""
    if not shutil.which("Xvfb") or not os.access(os.path.join(build, "gmxprepare"), os.X_OK):
        say("  (no Xvfb or no gmxprepare: the editor window is not checked)")
        return
    import xdisplay
    import gromacs_test
    harness.link(os.path.join(build, "gmxprepare"), os.path.join(s.home, "bin", "gmxprepare"))
    wrappers = os.path.join(s.state, "wrappers-ui")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    os.makedirs(png, exist_ok=True)
    if not s.services(True):
        check(False, "services came up for the editor window")
        return
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "uiprep",
                       os.path.join(FIXTURES, "1l2y.pdb"), "bare")
    urls = urls_of(out)
    if not check(rc == 0 and len(urls) == 3, "a study with a bare Prepare was made"):
        return
    prep = urls[1]
    with xdisplay.Display(screen="1920x1080x24") as display:
        cmddir = os.path.join(s.state, "mded-ui")
        os.makedirs(cmddir, exist_ok=True)
        genv = s.env({"DISPLAY": display.name, "ECCE_TEST_MDED": cmddir,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        ed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                                 "gmxprepare", "GMXPrepare")
        try:
            if not ed.up():
                return
            check(ed.cmd("open " + prep) == "ok", "the Prepare opens in gmxprepare")

            def geometry():
                return [int(x) for x in re.findall(r"\d+", ed.cmd("size"))]

            # P1: frame, page and virtual size; a scrollbar shows when the
            # virtual size exceeds the page
            g0 = geometry()
            say("  open size: %s; %s" % (g0, ed.cmd("layout")))
            check(len(g0) == 6 and 600 <= g0[0] <= 1160 and g0[1] <= 1000,
                  "opens about 1130 px wide at most, within the screen: %s" % g0)
            for what, cmds in (("protein", []),
                               ("mineral (MINFF)", ["set source minff"]),
                               ("mineral (ClayFF)", ["set mff clayff"])):
                for c in cmds:
                    ed.cmd(c)
                g = geometry()
                say("  %s: %s %s" % (what, g, ed.cmd("layout")))
                check(len(g) == 6 and g[4] <= g[2] and g[5] <= g[3],
                      "%s: no scrollbar at the opening size (page %s, content %s)"
                      % (what, g[2:4], g[4:6]))
                #  The height follows the source (no empty space, no scroll);
                #  the width does not change and the window stays on screen.
                check(g[0] == g0[0] and g[1] <= 1000,
                      "%s: same width, within the screen: %s" % (what, g[:2]))
            # P2: names follow the choices
            f = ed.cmd("fields")
            check("source_label=Mineral " in f + " " and "mineral_title=Mineral (ClayFF)" in f,
                  "the source is 'Mineral' and the box is named after ClayFF: %s"
                  % f.split("source_label=")[-1])
            ed.cmd("set mff minff")
            ed.cmd("snap " + os.path.join(png, "gmxprepare-ui-minff.png"))
            check("mineral_title=Mineral (MINFF)" in ed.cmd("fields"),
                  "and 'Mineral (MINFF)' with MINFF")
            # P3: the repeat field keeps its spaces
            for rep in ("1 1 1", "10 1 1"):
                ed.cmd("set mrep " + rep)
                check("<MinffReplicate>%s</MinffReplicate>" % rep in ed.cmd("model"),
                      "repeat %r reaches the model as typed" % rep)
            check(ed.cmd("set mrep 1 1 1") == "ok" and "repshown=1 1 1 repfields=1|1|1 " in ed.cmd("fields") + " ",
                  "and the field shows '1 1 1': %s" % ed.cmd("fields").split("repshown=")[-1][:12])
            # P4: Browse starts in the unit cells that ship
            cells = ed.cmd("mcelldir")
            names = os.listdir(cells) if os.path.isdir(cells) else []
            check(cells.rstrip("/").endswith("unit_cells") and len(
                [n for n in names if n.endswith(".pdb")]) >= 30
                  and not any(n.endswith(".log") for n in names),
                  "Browse starts in the bundled unit cells (%d .pdb): %s"
                  % (len(names), cells))
            # P6: Verify's two panes
            ed.cmd("set source protein")
            rep = ed.cmd("verifydialog " + os.path.join(png, "gmxprepare-verify.png"))
            say("  verify dialog: %s" % rep)
            m = re.match(r"upper (\d+) x (\d+) chars (\d+) \| lower (\d+) x (\d+) chars (\d+) \| shown 1", rep)
            check(m is not None and int(m.group(2)) > 100 and int(m.group(3)) > 300
                  and int(m.group(5)) > 60 and int(m.group(6)) > 20,
                  "Verify shows an upper and a lower pane with text")
            files = ed.cmd("verifyfiles")
            check("gromacs.gmxprep" in files and re.search(r"\d (bytes|kB|MB)", files)
                  and "Builder's structure" in files,
                  "the lower pane lists the staged inputs: %s" % files[:200])
            # P3: stored, closed, reopened: the repeat comes back as typed
            for rep in ("10 1 1", "1 1 1"):
                ed.cmd("set source minff")
                ed.cmd("set mrep " + rep)
                check(ed.cmd("save") == "ok", "Save with repeat %r" % rep)
                ed.close()
                ed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                                         "gmxprepare", "GMXPrepare")
                if not (ed.up() and ed.cmd("open " + prep) == "ok"):
                    check(False, "the editor reopens")
                    return
                f = ed.cmd("fields")
                check("repshown=%s repfields=%s " % (rep, "|".join(rep.split())) in f + " ",
                      "reopened, the repeat shows %r: %s" % (rep, f.split("repshown=")[-1][:20]))
        finally:
            ed.close()


def small_screen_section(s, build, png):
    """At 1024x600 the System page is shorter than its boxes and must scroll
    (#839): the page's virtual height is at least what the panel's sizer
    needs, so no box is cut off at the bottom, in all three sources."""
    if not shutil.which("Xvfb") or not os.access(os.path.join(build, "gmxprepare"), os.X_OK):
        say("  (no Xvfb or no gmxprepare: the small-screen window is not checked)")
        return
    import xdisplay
    import gromacs_test
    harness.link(os.path.join(build, "gmxprepare"), os.path.join(s.home, "bin", "gmxprepare"))
    wrappers = os.path.join(s.home, "wrappers-small")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    os.makedirs(png, exist_ok=True)
    if not s.services(True):
        check(False, "services came up for the small-screen editor")
        return
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "smallprep",
                       os.path.join(FIXTURES, "1l2y.pdb"), "bare")
    urls = urls_of(out)
    if not check(rc == 0 and len(urls) == 3, "a study with a bare Prepare was made"):
        return
    with xdisplay.Display(screen="1024x600x24") as display:
        cmddir = os.path.join(s.state, "mded-small")
        os.makedirs(cmddir, exist_ok=True)
        genv = s.env({"DISPLAY": display.name, "ECCE_TEST_MDED": cmddir,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        ed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                                 "gmxprepare", "GMXPrepare")
        try:
            if not ed.up():
                return
            check(ed.cmd("open " + urls[1]) == "ok", "the Prepare opens at 1024x600")
            for tag, cmds in (("protein", []), ("minff", ["set source minff"]),
                              ("clayff", ["set mff clayff"]),
                              ("protein-again", ["set source protein"])):
                for c in cmds:
                    ed.cmd(c)
                fit = ed.cmd("fit")
                say("  1024x600 %s: size %s; fit %s" % (tag, ed.cmd("size"), fit))
                say("  1024x600 %s layout: %s" % (tag, ed.cmd("layout")))
                n = [int(x) for x in re.findall(r"-?\d+", fit)]
                check(len(n) == 10 and n[3] >= n[7] and n[9] >= n[7]
                      and n[2] >= n[6] and n[8] >= n[6],
                      "%s: the page scrolls over all the panel needs "
                      "(virtual %s, needs %s, panel %s)" % (tag, n[2:4], n[6:8], n[8:10]))
                ed.cmd("snap " + os.path.join(png, "gmxprepare-1024x600-%s.png" % tag))
        finally:
            ed.close()


def minff_section(s, build, rundir, png):
    """The MINFF source: build in the editor, Prepare, then an Optimize.

    The mineral is the public pyrophyllite unit cell of the minff repository
    (fetched with min.ff, not stored here), repeated 4 x 3 x 3 with four
    Al -> Mg substitutions, so it carries a charge of -4 for the ions to
    neutralise.  Skipped without atomipy, min.ff or the editors."""
    sys.path.insert(0, os.path.join(REPO, "scripts"))
    try:
        import minff_topology as mt
        py = mt.find_atomipy_python()
        ffdir = mt.fetch_pinned()
    except Exception as e:
        say("  (MINFF is not checked: %s)" % e)
        return
    if not py:
        say("  (MINFF is not checked: atomipy is not installed)")
        return
    if not shutil.which("Xvfb"):
        say("  (no Xvfb: the MINFF editor is not checked)")
        return
    for exe in ("gmxprepare", "mdoptimize"):
        if not os.access(os.path.join(build, exe), os.X_OK):
            say("  (%s is not built: MINFF is not checked)" % exe)
            return
    import xdisplay
    import gromacs_test
    for exe in ("gmxprepare", "mdoptimize"):
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers-minff")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    if not s.services(True):
        check(False, "services came up for the MINFF section")
        return

    cell = os.path.join(ffdir, "Systems", "UC_conf",
                        "Pyrophyllite_Lee_Guggenheim_1981_GII_0.071.pdb")
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "minffprep",
                       os.path.join(FIXTURES, "1l2y.pdb"), "bare")
    urls = urls_of(out)
    if not check(rc == 0 and len(urls) == 3, "a study with a bare Prepare was made"):
        return
    prep, opt = urls[1], urls[2]
    ptask = prep.replace("file://", "").rstrip("/")
    otask = opt.replace("file://", "").rstrip("/")

    with xdisplay.Display() as display:
        cmddir = os.path.join(s.state, "mded-minff")
        os.makedirs(cmddir, exist_ok=True)
        genv = s.env({"DISPLAY": display.name, "ECCE_TEST_MDED": cmddir,
                      "ECCE_ATOMIPY_PYTHON": py, "ECCE_MINFF_DIR": ffdir,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        ed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                                 "gmxprepare", "GMXPrepare")
        try:
            if not ed.up():
                return
            check(ed.cmd("open " + prep) == "ok", "the Prepare opens in gmxprepare")
            check(ed.cmd("set source minff") == "ok", "source: Mineral (MINFF)")
            fields = ed.cmd("fields")
            check("source=minff" in fields and "water=opc3" in fields
                  and "waters=opc3,opc,spce,tip3p,tip3p-fb,tip4p-fb,tip4pew " in fields
                  and "dist=0 " in fields and "conc=0 " in fields
                  and "ions=Na,Cl" in fields and "built=0" in fields,
                  "MINFF's water models, ions and no water layer: %s" % fields)
            check(ed.cmd("set mcell " + cell) == "ok", "the unit cell is chosen")
            # G7: a 6 x 4 x 1 cell is wide but 0.9 nm high; the editor warns
            # until the water layer lengthens c (synthetic stand-in for the
            # .gro of the report)
            # G1: compact and scrollable, with the tall mineral page showing
            sz = [int(x) for x in re.findall(r"\d+", ed.cmd("size"))]
            check(len(sz) == 6 and sz[0] <= 1000 and sz[1] <= 960
                  and sz[5] <= sz[3],
                  "the editor opens within the screen and its mineral page needs no scroll: %s" % sz)
            ver = ed.cmd("verify")
            check("Mineral, MINFF" in ver and "no water layer: step2.gro" in ver
                  and "(mineral)" in ver,
                  "Verify before a build names the mineral recipe: %s" % ver[:200])
            # a bare cell: the editor builds it with a vacuum gap and says so
            bare = os.path.join(s.state, "bare-cell.pdb")
            with open(cell) as fin, open(bare, "w") as fout:
                for line in fin:
                    fout.write(re.sub(r"^(CRYST1\s+\S+\s+\S+)\s+\S+", r"\1   7.9000", line)
                               if line.startswith("CRYST1") else line)
            check(ed.cmd("set mcell " + bare) == "ok", "a bare cell is chosen")
            out = ed.cmd("set mbuild go", timeout=600)
            fields = ed.cmd("fields")
            check(out == "ok" and "was lengthened by" in fields
                  and "buildwarn=0" in fields,
                  "the bare cell is built with a gap, and the summary says so: %s"
                  % fields.split("mineral=")[-1][:200])
            check(ed.cmd("set mions IOD") == "ok" and "ionset=IOD" in ed.cmd("fields"),
                  "the IOD ion set is chosen")
            check(ed.cmd("set mions HFE") == "ok" and "ionset=HFE" in ed.cmd("fields"),
                  "and HFE again")
            check("rmin=0.6 " in ed.cmd("fields"), "minimum ion distance starts at 0.6 nm")
            ed.cmd("set rmin abc")
            ed.cmd("save")
            check("RMIN=0.6" in ed.cmd("recipe"), "an rmin that is not a number is not saved")
            check(ed.cmd("set rmin 0.45") == "ok", "minimum ion distance 0.45 nm")
            check(ed.cmd("set mcell " + cell) == "ok", "the unit cell is chosen again")
            check(ed.cmd("set mrep 6 4 1") == "ok", "repeat 6 4 1")
            out = ed.cmd("set mbuild go", timeout=600)
            check(out == "ok", "Build topology of the flat cell: %s" % out)
            check("cellwarning=1" in ed.cmd("fields"),
                  "no water: the editor warns the cell is too small for the cut-off")
            # P5: the warning names the axis, its length and the way out
            warn = ed.cmd("cellwarning")
            m = re.search(r"The box is ([\d.]+) nm along c \(1 unit cell\) and needs [\d.]+ nm: "
                          r"repeat the cell at least (\d+) times along c, or add at "
                          r"least ([\d.]+) nm of water, or lower the cut-off in the tasks\.", warn)
            check(m is not None and warn.startswith("The box is too small for the 0.9 nm cut-off")
                  and " along a " not in warn and " along b " not in warn,
                  "the warning names c, its length, the repeat and the water: %s" % warn)
            if m:
                check(ed.cmd("set dist " + m.group(3)) == "ok" and ed.cmd("cellwarning") == "",
                      "adding the water it names (%s nm) clears the warning" % m.group(3))
                ed.cmd("set dist 0")
            check(ed.cmd("set dist 2") == "ok" and "cellwarning=0" in ed.cmd("fields"),
                  "2 nm of water: no warning")
            ver = ed.cmd("verify")
            check("gmx solvate -cp step2.gro -cs spc216.gro" in ver
                  and re.search(r"rcoulomb = 0\.[0-5]\d*\b", ver) and "periodic-molecules = yes" in ver
                  and "-pname Na" in ver and "-neutral" in ver and "-rmin 0.45" in ver,
                  "Verify lists solvate, genion and the mineral's ions.mdp: %s" % ver[-420:])
            check(ed.cmd("set dist 0") == "ok" and "cellwarning=1" in ed.cmd("fields"),
                  "water layer off again: the warning returns")
            # P6 for a mineral: the lower pane lists the built files and the
            # topology's first lines
            files = ed.cmd("verifyfiles")
            check("conf.gmxmin" in files and "topol.gmxmin" in files and re.search(r"\d (bytes|kB|MB)", files)
                  and "min.ff/forcefield.itp" in files and "__SLASH__" not in files
                  and "first lines" in files and "MINFF system written by ECCE" in files,
                  "Verify's lower pane lists the mineral's inputs and topology: %s" % files[:300])
            rep = ed.cmd("verifydialog")
            check(re.search(r"lower \d+ x \d+ chars [1-9]\d{2,}", rep) is not None,
                  "the mineral's Verify dialog fills both panes: %s" % rep)
            check(ed.cmd("set mrep 4 3 3") == "ok" and
                  ed.cmd("set msubs Al,Mgo,4") == "ok" and
                  ed.cmd("set mseed 1") == "ok", "repeat 4 3 3, 4 Al -> Mgo, seed 1")
            shot = os.path.join(png, "gmxprepare-minff.png")
            os.makedirs(png, exist_ok=True)
            out = ed.cmd("set mbuild go", timeout=600)
            check(out == "ok", "Build topology ran minff_topology.py: %s" % out)
            fields = ed.cmd("fields")
            say("  fields: %s" % fields)
            check("built=1" in fields and "1440 atoms, charge -4.0" in fields,
                  "the editor reports 1440 atoms and charge -4: %s"
                  % fields.split("mineral=")[-1])
            check(ed.cmd("snap " + shot) == "saved", "window shot: %s" % shot)
            # a changed option marks the build as stale, but the files stay
            check(ed.cmd("set pname Ca") == "ok" and ed.cmd("set dist 2") == "ok"
                  and ed.cmd("set conc 0") == "ok", "Ca counter-ions, 2 nm of water")
            check(ed.cmd("set pname NA").startswith("refused"),
                  "a protein ion name is not offered for a mineral")
            ed.cmd("save")
            recipe = ed.cmd("recipe")
            check("SOURCE=minff" in recipe and "WATER=opc3" in recipe
                  and "DIST=2" in recipe and "PNAME=Ca" in recipe and "PQ=2" in recipe
                  and "CONC=0 " in recipe + " ", "Save stored the recipe: %s" % recipe)
            inputs = sorted(os.listdir(os.path.join(ptask, "Inputs")))
            say("  Prepare Inputs/: %s" % inputs)
            check(all(f in inputs for f in ("conf.gmxmin", "topol.gmxmin", "min.itp",
                                            "min.ff__SLASH__forcefield.itp",
                                            "min.ff__SLASH__ions.itp",
                                            "min.ff__SLASH__opc3.itp",
                                            "gromacs.gmxprep"))
                  and not any(f.endswith(".gmxpdb") for f in inputs),
                  "the task holds the structure, topology and includes")
            model = ed.cmd("model")
            check("<Source>minff</Source>" in model and "<MinffAngleK>500</MinffAngleK>" in model
                  and "<MinffReplicate>4 3 3</MinffReplicate>" in model,
                  "and the options in the model")

            rc, out = s.driver("mdsetup", prep, "localhost", rundir, s.user())
            check(rc == 0, "launch settings stored for the MINFF Prepare")
            rc, out = s.launch(prep)
            check(rc == 0, "Launch accepted the MINFF Prepare (no Builder structure, "
                  "no PDB): %s" % out.strip().splitlines()[-3:])
            state = s.waitState(prep, 900)
            check(state in ("completed", "loaded"), "the MINFF Prepare ran to %s" % state)
            outs = outputs(prep)
            say("  Prepare Outputs/: %s" % outs)
            check(any(o.endswith(".gmxtop") for o in outs)
                  and any(o.endswith(".gro") for o in outs) and "chemsys.pdb" in outs,
                  "with its topology, structure and chemsys.pdb")
            rc, stored = s.driver("progress", prep)
            say("  stored progress: %s" % stored.strip().replace("\n", " | ")[:400])
            check("done=yes" in stored and re.search(r"atoms=\d+", stored)
                  and "box=cell" in stored, "the Progress box has the summary")
            props = s.props(prep)
            say("  Prepare properties: %s" % props)
            check("NATOMS" in props and "NWATERS" in props, "and the properties")

            # ---- the Optimize after it, nothing attached ----------------
            oed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                                      "mdoptimize", "MDOptimize")
            try:
                if oed.up():
                    check(oed.cmd("open " + opt) == "ok", "the Optimize opens in its editor")
                    check(oed.cmd("set-steps 50") == "ok", "50 steps")
                    check(oed.cmd("save") == "ok", "Save")
                    mdp = open(os.path.join(otask, "Inputs", "gromacs.mdp")).read()
                    check(re.search(r"periodic-molecules\s*=\s*yes", mdp) is not None,
                          "the .mdp has periodic-molecules = yes from the cell")
                    rc, out = s.driver("mdsetup", opt, "localhost", rundir, s.user())
                    rc, out = s.launch(opt)
                    check(rc == 0, "Launch accepted the Optimize: %s"
                          % out.strip().splitlines()[-3:])
                    state = s.waitState(opt, 900)
                    check(state in ("completed", "loaded"), "the Optimize ran to %s" % state)
                    props = s.props(opt)
                    say("  Optimize properties: %s" % props)
                    check("TE" in props, "the Optimize stored its energies")
                    r = last_run_file(rundir, "min.ff__SLASH__forcefield.itp") or \
                        last_run_file(rundir, "forcefield.itp")
                    check(r is not None, "the force field includes reached the Optimize's run")
            finally:
                oed.close()

            # ---- a second Prepare after the Optimize (#397): it must stage
            # and run on its own structure, not the first Prepare's ----------
            rc, out = s.driver("gromacsaddprepare", urls[0], "prepare-1")
            more = urls_of(out)
            if not check(rc == 0 and len(more) == 1, "a Prepare was added after the Optimize"):
                return
            prep2 = more[0]
            ptask2 = prep2.replace("file://", "").rstrip("/")
            check(ed.cmd("open " + prep2) == "ok", "the second Prepare opens")
            check(ed.cmd("set source minff") == "ok" and ed.cmd("set mcell " + cell) == "ok"
                  and ed.cmd("set mrep 2 3 3") == "ok", "mineral, repeat 2 3 3")
            check(ed.cmd("set mbuild go", timeout=600) == "ok", "Build topology of the second Prepare")
            fields = ed.cmd("fields")
            check("720 atoms" in fields, "it holds 720 atoms, not 1440: %s" % fields.split("mineral=")[-1][:120])
            ed.cmd("save")
            rc, out = s.driver("mdsetup", prep2, "localhost", rundir, s.user())
            rc, out = s.launch(prep2)
            check(rc == 0 and "does not match" not in out,
                  "Launch accepted the second Prepare: %s" % out.strip().splitlines()[-3:])
            state = s.waitState(prep2, 900)
            check(state in ("completed", "loaded"), "the second Prepare ran to %s" % state)
            staged = os.path.join(ptask2, "Inputs", "conf.gmxmin")
            natoms = None
            if os.path.exists(staged):
                natoms = int(open(staged).read().splitlines()[1])
            check(natoms == 720, "its own conf.gmxmin has %s atoms" % natoms)
            rc, stored = s.driver("progress", prep2)
            m = re.search(r"atoms=(\d+)", stored)
            check(m is not None and m.group(1) == "720",
                  "the run built on its own 720 atoms (the first Prepare's gave 2480): %s"
                  % (m.group(0) if m else stored.strip()[-120:]))
        finally:
            ed.close()


def clayff_section(s, build, rundir):
    """The ClayFF source of the mineral box: a brucite supercell built in the
    editor, Prepare through the real Launch, then an Optimize.

    Built twice: with no M-O-H bend (no define in the topology), then with the
    Pouvreau bend and rigid water, whose defines must be in the staged
    topology and in the run directory grompp reads.  Skipped without atomipy,
    the minff repository download (for the cell) or the editors."""
    sys.path.insert(0, os.path.join(REPO, "scripts"))
    try:
        import minff_topology as mt
        py = mt.find_atomipy_python()
        ffdir = mt.fetch_pinned()
    except Exception as e:
        say("  (ClayFF is not checked: %s)" % e)
        return
    if not py:
        say("  (ClayFF is not checked: atomipy is not installed)")
        return
    if not shutil.which("Xvfb"):
        say("  (no Xvfb: the ClayFF editor is not checked)")
        return
    for exe in ("gmxprepare", "mdoptimize"):
        if not os.access(os.path.join(build, exe), os.X_OK):
            say("  (%s is not built: ClayFF is not checked)" % exe)
            return
    import xdisplay
    import gromacs_test
    for exe in ("gmxprepare", "mdoptimize"):
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers-clayff")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    if not s.services(True):
        check(False, "services came up for the ClayFF section")
        return

    cell = os.path.join(ffdir, "Systems", "UC_conf", "Brucite_GII_0.0027.pdb")
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "clayffprep",
                       os.path.join(FIXTURES, "1l2y.pdb"), "bare")
    urls = urls_of(out)
    if not check(rc == 0 and len(urls) == 3, "a study with a bare Prepare was made (ClayFF)"):
        return
    prep, opt = urls[1], urls[2]
    ptask = prep.replace("file://", "").rstrip("/")
    otask = opt.replace("file://", "").rstrip("/")

    def staged(name):
        f = os.path.join(ptask, "Inputs", name)
        return open(f).read() if os.path.isfile(f) else ""

    with xdisplay.Display() as display:
        cmddir = os.path.join(s.state, "mded-clayff")
        os.makedirs(cmddir, exist_ok=True)
        genv = s.env({"DISPLAY": display.name, "ECCE_TEST_MDED": cmddir,
                      "ECCE_ATOMIPY_PYTHON": py, "ECCE_MINFF_DIR": ffdir,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        ed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                                 "gmxprepare", "GMXPrepare")
        try:
            if not ed.up():
                return
            check(ed.cmd("open " + prep) == "ok", "the Prepare opens (ClayFF)")
            check(ed.cmd("set source minff") == "ok", "source: Mineral")
            fields = ed.cmd("fields")
            check("mff=minff" in fields and "water=opc3" in fields,
                  "MINFF is the default force field of the mineral: %s" % fields)
            check(ed.cmd("set mff clayff") == "ok", "force field: ClayFF")
            fields = ed.cmd("fields")
            check("mff=clayff" in fields and "water=spc " in fields
                  and "waters=spc " in fields and "ions=Na,Cl" in fields
                  and "bend=none" in fields and "rigid=0" in fields,
                  "ClayFF: SPC water, its ions, no bend, flexible water: %s" % fields)
            check(ed.cmd("set pname Mg").startswith("refused"),
                  "an ion ClayFF has no parameters for is not offered")
            check(ed.cmd("set mcell " + cell) == "ok", "the unit cell is chosen")
            check(ed.cmd("set mrep 8 8 4") == "ok", "repeat 8 8 4")
            check(ed.cmd("set dist 1") == "ok" and ed.cmd("set conc 0") == "ok",
                  "1 nm of water, no salt")
            out = ed.cmd("set mbuild go", timeout=600)
            fields = ed.cmd("fields")
            check(out == "ok" and "1280 atoms" in fields and "ClayFF" in fields
                  and "buildwarn=0" in fields,
                  "Build topology with ClayFF: %s %s" % (out, fields.split("mineral=")[-1][:200]))
            top = staged("topol.gmxmin")
            check('#include "clayff.ff/forcefield.itp"' in top
                  and "CLAYFF_MOH" not in top and "RIGID_WATER" not in top,
                  "bend none: no define in the topology")
            # an option changed after a build: the old topology stays until Build
            check(ed.cmd("set mbend moh") == "ok" and ed.cmd("set mrigid 1") == "ok",
                  "M-O-H bend of Pouvreau 2017, rigid water")
            check("bend=moh" in ed.cmd("fields") and "CLAYFF_MOH" not in staged("topol.gmxmin"),
                  "the stored topology is stale until Build")
            out = ed.cmd("set mbuild go", timeout=600)
            top = staged("topol.gmxmin")
            check(out == "ok" and re.search(r"^#define CLAYFF_MOH$", top, re.M)
                  and re.search(r"^#define RIGID_WATER$", top, re.M),
                  "the rebuilt topology defines CLAYFF_MOH and RIGID_WATER: %s" % out)
            ed.cmd("save")
            recipe = ed.cmd("recipe")
            check("SOURCE=minff" in recipe and "WATER=spc" in recipe,
                  "the recipe has the mineral source and SPC water: %s" % recipe)
            model = ed.cmd("model")
            check("<MineralForceField>clayff</MineralForceField>" in model
                  and "<ClayffBend>moh</ClayffBend>" in model
                  and "<ClayffRigidWater>1</ClayffRigidWater>" in model,
                  "and ClayFF, the bend and the water in the model")
            inputs = sorted(os.listdir(os.path.join(ptask, "Inputs")))
            say("  Prepare Inputs/: %s" % inputs)
            need = ["conf.gmxmin", "topol.gmxmin", "min.itp", "gromacs.gmxprep"] + [
                "clayff.ff__SLASH__" + f for f in
                ("forcefield.itp", "ffnonbonded.itp", "ffbonded.itp", "ions.itp", "spc.itp")]
            check(all(f in inputs for f in need)
                  and not any(f.startswith("min.ff__") for f in inputs),
                  "the task holds the clayff.ff files, not min.ff's")

            rc, out = s.driver("mdsetup", prep, "localhost", rundir, s.user())
            check(rc == 0, "launch settings stored for the ClayFF Prepare")
            rc, out = s.launch(prep)
            check(rc == 0, "Launch accepted the ClayFF Prepare: %s"
                  % out.strip().splitlines()[-3:])
            state = s.waitState(prep, 900)
            check(state in ("completed", "loaded"), "the ClayFF Prepare ran to %s" % state)
            outs = outputs(prep)
            check(any(o.endswith(".gmxtop") for o in outs) and "chemsys.pdb" in outs,
                  "with its topology and chemsys.pdb: %s" % outs)
            rt = last_run_file(rundir, "topol.top")
            rtext = open(rt).read() if rt else ""
            check("#define CLAYFF_MOH" in rtext and "#define RIGID_WATER" in rtext
                  and re.search(r"^SOL\s+\d+", rtext, re.M),
                  "the run's topology holds the defines and the water layer")
            check(last_run_file(rundir, "forcefield.itp") is not None,
                  "clayff.ff's folder was restored in the run directory")

            oed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                                      "mdoptimize", "MDOptimize")
            try:
                if oed.up():
                    check(oed.cmd("open " + opt) == "ok", "the Optimize opens")
                    check(oed.cmd("set-steps 50") == "ok" and oed.cmd("save") == "ok",
                          "50 steps, Save")
                    rc, out = s.driver("mdsetup", opt, "localhost", rundir, s.user())
                    rc, out = s.launch(opt)
                    check(rc == 0, "Launch accepted the Optimize: %s"
                          % out.strip().splitlines()[-3:])
                    state = s.waitState(opt, 900)
                    check(state in ("completed", "loaded"), "the ClayFF Optimize ran to %s" % state)
                    check("TE" in s.props(opt), "the Optimize stored its energies")
                    ro = last_run_file(rundir, "clayff.ff/ffbonded.itp")
                    check(ro is not None and os.path.dirname(ro) != os.path.dirname(rt or ""),
                          "the ClayFF includes reached the Optimize's own run directory")
            finally:
                oed.close()

            # back to MINFF in the editor: its water and ions return
            check(ed.cmd("set mff minff") == "ok" and "water=opc3" in ed.cmd("fields")
                  and "mff=minff" in ed.cmd("fields"), "MINFF again: its water model returns")
        finally:
            ed.close()


def gmx_top(gmx):
    """The directory of GROMACS's force field folders, or None."""
    cands = [os.environ.get("GMXDATA", "") and os.path.join(os.environ["GMXDATA"], "top"),
             os.path.join(os.path.dirname(os.path.dirname(gmx)), "share", "gromacs", "top"),
             "/usr/share/gromacs/top", "/usr/local/gromacs/share/gromacs/top"]
    for c in cands:
        if c and os.path.isdir(os.path.join(c, "amber99sb-ildn.ff")):
            return c
    return None


def ffimport_section(s, build, rundir, gmx):
    """Import a force field in the Prepare editor and run Prepare + Optimize with it."""
    import zipfile
    if not shutil.which("Xvfb"):
        say("  (no Xvfb: force-field import is not checked)")
        return
    top = gmx_top(gmx)
    if top is None:
        say("  (no GROMACS force field folders found: force-field import is not checked)")
        return
    for exe in ("gmxprepare",):
        if not os.access(os.path.join(build, exe), os.X_OK):
            say("  (%s is not built: force-field import is not checked)" % exe)
            return
    import xdisplay
    import gromacs_test
    harness.link(os.path.join(build, "gmxprepare"), os.path.join(s.home, "bin", "gmxprepare"))
    gw = os.path.join(REPO, "packaging", "gateway")
    for name in os.listdir(gw):
        if name.startswith("ecce-"):
            harness.link(os.path.join(gw, name), os.path.join(s.home, "bin", name))
    wrappers = os.path.join(s.state, "wrappers-ff")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    if not s.services(True):
        check(False, "services came up for the import section")
        return

    # the test force fields: a built-in copied under a new name
    work = os.path.join(s.state, "fftest")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    good = os.path.join(work, "ecce-test-amber.ff")
    shutil.copytree(os.path.join(top, "amber99sb-ildn.ff"), good)
    with open(os.path.join(good, "forcefield.doc"), "w") as h:
        h.write("\nECCE test copy of AMBER99SB-ILDN\n")
    zgood = os.path.join(work, "ecce-test-amber.zip")
    with zipfile.ZipFile(zgood, "w") as z:
        for dp, _, fs in os.walk(good):
            for f in fs:
                full = os.path.join(dp, f)
                z.write(full, os.path.join("ecce-test-amber.ff", os.path.relpath(full, good)))
    noitp = os.path.join(work, "noitp.ff")
    shutil.copytree(good, noitp)
    os.unlink(os.path.join(noitp, "forcefield.itp"))
    nortp = os.path.join(work, "nortp.ff")
    shutil.copytree(good, nortp)
    for f in glob.glob(os.path.join(nortp, "*.rtp")):
        os.unlink(f)
    noext = os.path.join(work, "plainfolder")
    shutil.copytree(good, noext)
    zdots = os.path.join(work, "dots.zip")
    with zipfile.ZipFile(zdots, "w") as z:
        z.write(os.path.join(good, "forcefield.itp"), "evil.ff/forcefield.itp")
        z.write(os.path.join(good, "aminoacids.rtp"), "evil.ff/../../escape.rtp")
    zabs = os.path.join(work, "abs.zip")
    with zipfile.ZipFile(zabs, "w") as z:
        z.write(os.path.join(good, "forcefield.itp"), "evil.ff/forcefield.itp")
        z.writestr(zipfile.ZipInfo("/tmp/escape.rtp"), "x")
    zempty = os.path.join(work, "nothing.zip")
    with zipfile.ZipFile(zempty, "w") as z:
        z.writestr("readme.txt", "no force field here")
    lib = os.path.join(s.env()["ECCE_REALUSERHOME"], ".ECCE", "forcefields")

    rc, out = s.driver("gromacsprepstudy", s.userUrl(), "ffimp",
                       os.path.join(FIXTURES, "1l2y.pdb"),
                       "ff=amber99sb-ildn", "water=tip3p", "conc=0.15")
    urls = urls_of(out)
    if not check(rc == 0 and len(urls) == 3, "a study for the import was made: %s"
                 % out.strip().replace("\n", " | ")[:300]):
        return
    study, prep, opt = urls
    ptask = prep.replace("file://", "").rstrip("/")
    for u in (prep, opt):
        s.driver("mdsetup", u, "localhost", rundir, s.user())

    with xdisplay.Display() as display:
        cmddir = os.path.join(s.state, "mded-ff")
        os.makedirs(cmddir, exist_ok=True)
        genv = s.env({"DISPLAY": display.name, "ECCE_TEST_MDED": cmddir,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        ed = gromacs_test.Editor(s, display, genv, wrappers, cmddir,
                                 "gmxprepare", "GMXPrepare")
        try:
            if not ed.up():
                return
            check(ed.cmd("open " + prep) == "ok", "the Prepare opens in gmxprepare")

            # ---- refusals: nothing reaches the library -------------------
            r = ed.cmd("set ffimport " + noitp)
            check(r.startswith("refused") and "forcefield.itp" in r, "no forcefield.itp: %s" % r)
            r = ed.cmd("set ffimport " + nortp)
            check(r.startswith("refused") and ".rtp" in r and "topology" in r,
                  "no .rtp, pdb2gmx cannot use it: %s" % r)
            r = ed.cmd("set ffimport " + noext)
            check(r.startswith("refused") and ".ff" in r, "a folder not named .ff: %s" % r)
            r = ed.cmd("set ffimport " + zdots)
            check(r.startswith("refused") and ".." in r, "a zip entry with ..: %s" % r)
            r = ed.cmd("set ffimport " + zabs)
            check(r.startswith("refused") and "absolute" in r, "a zip entry with an absolute path: %s" % r)
            r = ed.cmd("set ffimport " + zempty)
            check(r.startswith("refused") and ".ff" in r, "a zip without a .ff folder: %s" % r)
            check(not os.path.exists("/tmp/escape.rtp") and
                  not os.path.exists(os.path.join(os.path.dirname(lib), "escape.rtp")),
                  "nothing was written outside the library")
            check(not os.path.isdir(lib) or not [f for f in os.listdir(lib)],
                  "the refusals left the library empty: %s"
                  % (os.listdir(lib) if os.path.isdir(lib) else "no library"))
            check("ff=amber99sb-ildn" in ed.cmd("fields"), "the choice is unchanged by them")

            # ---- a folder, then the same as a zip ------------------------
            r = ed.cmd("set ffimport " + good)
            check(r == "ok", "the folder is imported: %s" % r)
            check(os.path.isfile(os.path.join(lib, "ecce-test-amber.ff", "forcefield.itp"))
                  and os.path.isfile(os.path.join(lib, "ecce-test-amber.ff", "aminoacids.rtp")),
                  "it is in the user's library: %s" % lib)
            check("ff=ecce-test-amber " in ed.cmd("fields") + " ", "and selected: %s" % ed.cmd("fields"))
            choices = ed.cmd("ffchoices")
            check(choices.endswith("ECCE test copy of AMBER99SB-ILDN (imported)|Other (GMXLIB)"),
                  "the choice lists it as imported, before Other: %s" % choices)
            r = ed.cmd("set ffimport " + good)
            check(r.startswith("refused") and "cancelled" in r, "a second import of the name asks: %s" % r)
            ed.cmd("set ffclash replace")
            r = ed.cmd("set ffimport " + zgood)
            check(r == "ok", "replacing it from the zip works: %s" % r)
            ed.cmd("set ffclash cancel")
            # a built-in name is a clash too
            builtin = os.path.join(work, "amber99sb-ildn.ff")
            shutil.copytree(good, builtin)
            r = ed.cmd("set ffimport " + builtin)
            check(r.startswith("refused") and "cancelled" in r, "a built-in name asks as well: %s" % r)
            check(ed.cmd("set ff ecce-test-amber") == "ok", "the imported force field is chosen")
            check(ed.cmd("set water tip3p") == "ok", "TIP3P chosen")
            ed.cmd("save")
            recipe = ed.cmd("recipe")
            check("FF=ecce-test-amber" in recipe, "the recipe names the folder: %s" % recipe)
            check("<ForceField>ecce-test-amber</ForceField>" in ed.cmd("model"),
                  "and the model does")
            inputs = sorted(os.listdir(os.path.join(ptask, "Inputs")))
            say("  Prepare Inputs/: %s" % inputs)
            check("ecce-test-amber.ff__SLASH__forcefield.itp.gmxff" in inputs and
                  "ecce-test-amber.ff__SLASH__aminoacids.rtp.gmxff" in inputs and
                  "ecce-test-amber.ff__SLASH__watermodels.dat.gmxff" in inputs,
                  "the folder's files are inputs of the Prepare")
            n = len([f for f in os.listdir(good)])
            check(len([f for f in inputs if "ecce-test-amber.ff__SLASH__" in f]) == n,
                  "all %d of them" % n)

            # ---- Prepare, then the Optimize with nothing attached --------
            rc, out = s.launch(prep)
            check(rc == 0, "Launch accepted the Prepare: %s" % out.strip().splitlines()[-3:])
            state = s.waitState(prep, 600)
            check(state in ("completed", "loaded"), "the Prepare ran to %s" % state)
            outs = outputs(prep)
            tops = [o for o in outs if o.endswith(".gmxtop")]
            check(bool(tops) and any(o.endswith(".gro") for o in outs),
                  "with its topology and structure: %s" % outs)
            if tops:
                text = open(os.path.join(ptask, "Outputs", tops[0])).read()
                check("ecce-test-amber.ff/forcefield.itp" in text,
                      "the topology includes the imported force field")
            r = last_run_file(rundir, "topol.top")
            check(r is not None and os.path.isfile(os.path.join(
                os.path.dirname(r), "ecce-test-amber.ff", "forcefield.itp")),
                "the Prepare's run directory holds <name>.ff")
            rc, out = s.launch(opt)
            check(rc == 0, "Launch accepted the Optimize: %s" % out.strip().splitlines()[-3:])
            state = s.waitState(opt, 900)
            check(state in ("completed", "loaded"), "the Optimize ran to %s" % state)
            r = last_run_file(rundir, "topol.top")
            check(r is not None and os.path.isfile(os.path.join(
                os.path.dirname(r), "ecce-test-amber.ff", "forcefield.itp"))
                and os.path.isfile(os.path.join(os.path.dirname(r), "conf.gro")),
                "the Optimize's own run directory holds <name>.ff")
            check("TE" in s.props(opt), "the Optimize stored its energies")

            # ---- the library entry gone: the task keeps what it staged ---
            shutil.rmtree(os.path.join(lib, "ecce-test-amber.ff"))
            check(ed.cmd("open " + prep) == "ok", "the Prepare opens again")
            f = ed.cmd("fields")
            check("ff=ecce-test-amber " in f + " ", "the name is kept without the library entry: %s" % f)
            check("ecce-test-amber.ff__SLASH__forcefield.itp.gmxff" in
                  os.listdir(os.path.join(ptask, "Inputs")),
                  "and the staged copy stays with the task")
        finally:
            ed.close()


if __name__ == "__main__":
    sys.exit(main())
