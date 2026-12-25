#!/usr/bin/env python3
"""GROMACS Prepare with a system built by a code pack, and what the later steps
take over from it (#1204, #1206), in the real windows on a display of its own.

Prepare: choose lipids and shares, build, read what was built, reopen, leaflets
that differ, a wrong share, another source and back.  Optimize, Equilibrate and
Dynamics: the settings the topology asks for stand in their fields while the
user has set nothing, follow a new build, and stay once the user changed one;
Verify names what differs.  No GROMACS is needed.

    tests/apps/prepare_pack_source_test.py --build BUILD [--png FOLDER]
"""
import argparse
import os
import re
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))
sys.path.insert(1, HERE)
import harness  # noqa: E402
import gromacs_test  # noqa: E402

TOOLS = ("gmxprepare", "mdoptimize", "mddynamics")
failures = gromacs_test.failures
check = gromacs_test.check


def stored(task):
    """{name: path} of the files of a task, which lie in its subfolders."""
    return {n: os.path.join(d, n) for d, _, names in os.walk(task) for n in names}


def mdp(task):
    path = stored(task).get("gromacs.mdp")
    if not path:
        return {}
    with open(path) as f:
        rows = [line.split(";")[0].partition("=") for line in f]
    return {k.strip().replace("_", "-"): " ".join(v.split()) for k, eq, v in rows if eq}


def has(task, what, **wanted):
    got = mdp(task)
    bad = ["%s = %s, not %s" % (k, got.get(k.replace("_", "-")), v)
           for k, v in wanted.items() if got.get(k.replace("_", "-"), "").lower() != v.lower()]
    check(not bad, "%s%s" % (what, ": " + "; ".join(bad) if bad else ""))


class Windows:
    def __init__(self, s, build, display, png):
        self.s, self.display, self.png = s, display, png
        self.wrappers = os.path.join(s.state, "wrappers")
        shutil.copytree(os.path.join(build, "wrappers"), self.wrappers)
        for entry in os.listdir(self.wrappers):
            os.chmod(os.path.join(self.wrappers, entry), 0o755)
        for exe in TOOLS:
            harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
        self.cmddir = os.path.join(s.state, "mded")
        os.makedirs(self.cmddir)
        packs = os.environ.get("ECCE_PACK_DIRS") or os.path.join(build, "test-packs")
        self.env = s.env({"DISPLAY": display.name, "ECCE_TEST_MDED": self.cmddir, "ECCE_PACK_DIRS": packs,
                          "ECCE_FEEDBACK_STDERR": "1",
                          "PATH": self.wrappers + os.pathsep + s.env()["PATH"]})

    def open(self, binary, app, url):
        ed = gromacs_test.Editor(self.s, self.display, self.env, self.wrappers, self.cmddir, binary, app)
        ed.logname = os.path.join(self.s.state, binary + ".log")
        ed.start = os.path.getsize(ed.logname)
        if not ed.up() or not check(ed.cmd("open " + url) == "ok", "%s opens the task" % app):
            ed.close()
            raise SystemExit(1)
        return ed

    def shot(self, ed, name):
        if self.png:
            ed.cmd("snap " + os.path.join(self.png, "1206-%s.png" % name))


def said(ed):
    """What the message area showed since the window opened."""
    with open(ed.logname, errors="replace") as f:
        f.seek(ed.start)
        return [line[10:].strip() for line in f if line.startswith("FEEDBACK: ")]


def field(ed, name):
    m = re.search(r"(?:^| )%s=(.*?)(?= [a-z_]+=|$)" % name, ed.cmd("fields"))
    return m[1] if m else None


def setting(ed, name, value):
    answer = ed.cmd("set pack:%s %s" % (name, value))
    return check(answer == "ok", "%s: %s (%s)" % (name, value, answer))


def fits(ed, what):
    m = re.search(r"frame (\d+) (\d+) page (\d+) (\d+) virtual (\d+) (\d+)", ed.cmd("size"))
    fit = re.search(r"need (\d+) (\d+)", ed.cmd("fit"))
    if check(bool(m and fit), "%s: the size is told" % what):
        w, h, pw, ph, vw, vh = map(int, m.groups())
        nw, nh = map(int, fit.groups())
        check(w <= 1366 and h <= 768, "%s: the window fits 1366 x 768 (%d x %d)" % (what, w, h))
        check(nh <= vh and nw <= pw, "%s: no line is cut off at the right (needs %d x %d, page %d x %d)"
              % (what, nw, nh, pw, ph))


def numbers(w, url, folder):
    """A wrong number in a field that is greyed keeps nobody from saving (#1146)."""
    def saved(ed, what, wanted, **values):
        """Saves; wanted: the recipe is written."""
        path = stored(folder).get("gromacs.gmxprep")
        if path:                # a line of our own tells the old recipe from a new one
            with open(path, "a") as f:
                f.write("# old\n")
        ed.cmd("save")
        path = stored(folder).get("gromacs.gmxprep")
        lines = open(path).read().split() if path else ["old"]
        check(("old" not in lines) == wanted and all("%s=%s" % v in lines for v in values.items()),
              "%s: %s (%s)" % (what, "it is saved" if wanted else "it is not saved", " ".join(lines)))

    ed = w.open("gmxprepare", "GMXPrepare", url)
    try:
        for name, bad, good, words in (("dist", "0", "1.2", "distance to the box edge"),
                                       ("center", "1 2", "-", "solute centre"),
                                       ("size", "5 5", "-", "box size")):
            ed.cmd("set box cubic")
            ed.cmd("set %s %s" % (name, bad))
            check(words in said(ed)[-1], name + ": the wrong number is told")
            saved(ed, name + " wrong", False)
            check(ed.cmd("set box cell") == "ok", name + ": the structure's own cell")
            saved(ed, name + " wrong but greyed", True, BOX="cell")
            ed.cmd("set box cubic")
            check(words in said(ed)[-1], name + ": told again when the field counts again")
            saved(ed, name + " wrong again", False)
            ed.cmd("set %s %s" % (name, good))
            saved(ed, name + " right", True, BOX="cubic")
        ed.cmd("set dist 0")
        check(ed.cmd("set size 7 7 7") == "ok", "a size replaces the distance")
        saved(ed, "dist wrong, a size given", True)
        ed.cmd("set size -")
        ed.cmd("set dist 1")
    finally:
        ed.close()


def prepare(w, url, folder):
    ed = w.open("gmxprepare", "GMXPrepare", url)
    try:
        check(ed.cmd("set source martini") == "ok", "the pack's source can be chosen")
        check(field(ed, "source") == "built" and field(ed, "pack") == "martini", "it is the source: " + ed.cmd("fields")[:300])
        check("Nothing has been built" in (field(ed, "packtext") or ""), "it says that nothing is built yet")
        fits(ed, "default")
        w.shot(ed, "1-default")
        check(ed.cmd("set pack:Share2 30").startswith("refused"), "no share without a lipid")
        setting(ed, "Share1", "50")
        for row, lipid, share in ((2, "POPE", 20), (3, "DOPC", 10), (4, "CHOL", 20)):
            setting(ed, "Lipid%d" % row, lipid)
            setting(ed, "Share%d" % row, share)
        check("add up to 80 %" in said(ed)[-1], "the sum is told until it is 100")
        fits(ed, "four lipids")
        w.shot(ed, "2-four-lipids")
        check(ed.cmd("set pbuild go", timeout=180) == "ok", "it is built")
        text = field(ed, "packtext") or ""
        check(all(t in text for t in ("32 POPC", "13 POPE", "CHOL", "Water:", "doi")), "the text tells what was built")
        w.shot(ed, "3-built")
        check(ed.cmd("save") == "ok", "it is saved")
        files = stored(folder)
        check(all(n in files for n in ("topol.gmxmin", "conf.gmxmin", "index.ndx")), "the files are with the task")
        check(any(n.endswith(".beads") for n in files), "the Viewer has the beads")
        values = field(ed, "packvalues")
    finally:
        ed.close()

    ed = w.open("gmxprepare", "GMXPrepare", url)
    try:
        check(field(ed, "packvalues") == values, "reopened, the settings are the same")
        check(field(ed, "packtext") == text, "reopened, the text is the same")
        w.shot(ed, "4-reopened")
        setting(ed, "Leaflets", "each")
        setting(ed, "LowerLipid1", "DPPC")
        setting(ed, "LowerLipid2", "CHOL")
        setting(ed, "LowerShare2", "30")
        setting(ed, "LowerShare1", "60")
        check("have changed since" in (field(ed, "packtext") or ""), "after a change it says that it must be built again")
        fits(ed, "own lower leaflet")
        w.shot(ed, "5-own-lower-leaflet")
        check(ed.cmd("set pbuild go", timeout=180) == "ok", "leaflets that differ are built")
        text = field(ed, "packtext") or ""
        check("Upper leaflet" in text and "Lower leaflet" in text and "add up to 90 %" in text,
              "the text tells both leaflets and that the shares were not 100 %")
        w.shot(ed, "6-shares-90")
        check(any("Lower leaflet: the shares add up to 90 %" in t for t in said(ed)), "the sum is told while typing")
        ed.cmd("frame 1366 768")
        time.sleep(1)
        fits(ed, "1366 x 768")
        w.shot(ed, "6-wide")
        for n in (1, 2):
            setting(ed, "LowerShare%d" % n, "0")
        check("at least one lipid" in ed.cmd("set pbuild go", timeout=180), "all shares 0: told, not built")
        w.shot(ed, "7-no-share")
        check(ed.cmd("set source protein") == "ok", "to a protein")
        check(ed.cmd("save") == "ok", "saved as a protein")
        check(not any(n.endswith(".beads") for n in stored(folder)), "the beads are gone from the Viewer")
        w.shot(ed, "8-protein")
        check(ed.cmd("set source martini") == "ok", "and back")
        check("Nothing has been built" in (field(ed, "packtext") or ""), "it must be built again")
        ed.cmd("set pack:Leaflets the")
        check(ed.cmd("set pbuild go", timeout=180) == "ok", "it can be built again")
        check(ed.cmd("save") == "ok", "and saved")
        check(any(n.endswith(".beads") for n in stored(folder)), "with its beads")
        check(ed.cmd("set pack:Seed 2").startswith("refused"), "a ready bilayer asks for no number of the start")
        setting(ed, "Start", "random")
        setting(ed, "Seed", "2")
        check(ed.cmd("set pack:Leaflets each").startswith("refused"), "a random mixture has no leaflets")
        fits(ed, "random mixture")
        check(ed.cmd("set pbuild go", timeout=180) == "ok", "a random mixture is built")
        check("Not every start ends in a bilayer" in (field(ed, "packtext") or ""), "it says that not every start succeeds")
        w.shot(ed, "9-random")
        setting(ed, "Start", "ready")
        check(ed.cmd("set pbuild go", timeout=180) == "ok", "and a ready bilayer again")
        check(ed.cmd("save") == "ok", "saved")
    finally:
        ed.close()


def shots(w, ed, step):
    for tab in ed.cmd("tabs").split("|"):
        if w.png and ed.cmd("tab " + tab) == "ok":
            w.shot(ed, "%s-%s" % (step, tab.lower().replace(" ", "-")))


def untouched(w, url, folder):
    """Without a topology that asks for something the editor is as it always was."""
    ed = w.open("mddynamics", "MDDynamics", url)
    try:
        run = ed.cmd("run")
        check("reaction" not in run and "Membrane" not in run, "before Build, Equilibrate has ECCE's own settings")
        check(not any("taken over" in t for t in said(ed)), "and nothing is said of taking over")
        check("asks for" not in ed.cmd("verify-checks"), "nor by Verify")
        ed.cmd("pairlist-set 25")
        check(ed.cmd("save") == "ok", "a pair list interval is typed and saved")
        has(folder, "it is in the .mdp", nstlist="25")
    finally:
        ed.close()
    ed = w.open("mddynamics", "MDDynamics", url)
    try:
        ed.cmd("pairlist-set 10")
        check(ed.cmd("save") == "ok", "and set back")
        has(folder, "ECCE's own 10 is in the .mdp", nstlist="10")
    finally:
        ed.close()


def later(w, urls, folders):
    forces = dict(coulombtype="reaction-field", rcoulomb="1.1", rvdw="1.1", epsilon_r="15", nstlist="20", rlist="1.35")
    taken = "taken over from the topology"
    ed = w.open("mdoptimize", "MDOptimize", urls["optimize"])
    try:
        has(folders["optimize"], "Optimize has the settings", integrator="steep", nsteps="3000", define="-DFLEXIBLE", **forces)
        check(any(taken in t for t in said(ed)), "it says where they come from")
        check(any("Prepare has not run yet" in t for t in said(ed)), "and that Prepare must run first")
        shots(w, ed, "optimize")
        check("asks for" not in ed.cmd("verify-checks"), "Verify has nothing against them")
    finally:
        ed.close()
    ed = w.open("mddynamics", "MDDynamics", urls["equilibrate"])
    try:
        has(folders["equilibrate"], "Equilibrate has the settings", dt="0.01", nsteps="100000",
            pcoupltype="semiisotropic", tc_grps="membrane solvent", **forces)
        shots(w, ed, "equilibrate")
    finally:
        ed.close()
    ed = w.open("mddynamics", "MDDynamics", urls["dynamics"])
    try:
        has(folders["dynamics"], "Dynamics has the settings", dt="0.02", nsteps="1500000", ref_t="310 310", **forces)
        run = ed.cmd("run")
        check("tcgroups=1" in run and "Membrane = mol:POPC" in run and "pcoupltype=1" in run,
              "they stand in the fields of Run settings")
        shots(w, ed, "dynamics")
    finally:
        ed.close()

    # A new build: untouched settings follow it, the user's own stay.
    ed = w.open("mddynamics", "MDDynamics", urls["equilibrate"])
    ed.cmd("temperature-set 325")
    check(ed.cmd("save") == "ok", "the user changes the temperature of Equilibrate")
    ed.close()
    ed = w.open("gmxprepare", "GMXPrepare", urls["prepare"])
    ed.cmd("set pack:Temperature 300")
    check(ed.cmd("set pbuild go", timeout=180) == "ok" and ed.cmd("save") == "ok", "built again for 300 K")
    ed.close()
    ed = w.open("mddynamics", "MDDynamics", urls["dynamics"])
    has(folders["dynamics"], "untouched settings follow the new build", ref_t="300 300")
    ed.close()
    ed = w.open("mddynamics", "MDDynamics", urls["equilibrate"])
    try:
        has(folders["equilibrate"], "the user's own stay", ref_t="325 325")
        check(not any(taken in t for t in said(ed)), "and nothing is said of taking over")
        # The bonds held fixed: chosen, stored, shown again; an extra line wins and is shown (#1507).
        check(ed.cmd("bonds") == "None", "Constraints shows what Martini asks: " + ed.cmd("bonds"))
        check(ed.cmd("bonds all-bonds").startswith("All bonds") and ed.cmd("save") == "ok", "all bonds are chosen")
        has(folders["equilibrate"], "and written", constraints="all-bonds")
        ed.cmd("tab Constraints")
        w.shot(ed, "constraints")
        ed.close()
        ed = w.open("mddynamics", "MDDynamics", urls["equilibrate"])
        check(ed.cmd("bonds").startswith("All bonds"), "opened again it shows them: " + ed.cmd("bonds"))
        ed.cmd("run-set extra constraints = h-bonds")
        check(ed.cmd("bonds").startswith("h-bonds (extra") and "extra" in ed.cmd("bonds none"),
              "an extra line is shown instead: " + ed.cmd("bonds"))
        ed.cmd("run-set extra epsilon_r = 1")
        text = ed.cmd("verify-checks")
        check("Martini 3" in text and "epsilon-r is usually 15, this run has 1" in text, "Verify names what differs: " + text[:200])
        check("Prepare has not run yet" in text, "and says that the system is the one Prepare built")
        w.shot(ed, "changed")
    finally:
        ed.close()


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build")
    ap.add_argument("--png", help="folder for pictures of the windows")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    if any(not os.access(os.path.join(build, t), os.X_OK) for t in TOOLS):
        harness.skip("the editors are not built")
    harness.prerequisites(build, ())
    import xdisplay
    if args.png:
        os.makedirs(args.png, exist_ok=True)
    true = shutil.which("true")
    s = harness.Session(build, "packsource", {"GROMACS": true}, local=True, keep=args.keep)
    try:
        s.registerMachine("localhost", "Shell", {"GROMACS": true})
        if not check(s.services(True), "services came up"):
            return 1
        pdb = os.path.join(REPO, "tests", "gromacs_md", "fixtures", "1l2y.pdb")
        rc, out = s.driver("gromacsprepstudy", s.userUrl(), "membrane", pdb, "bare", "equilibrate", "dynamics")
        found = [line.strip() for line in out.splitlines() if line.startswith("file://")]
        if not check(rc == 0 and len(found) == 5, "a study was made (%d)" % len(found)):
            print(out)
            return 1
        urls = dict(zip(("study", "prepare", "optimize", "equilibrate", "dynamics"), found))
        folders = {k: u.replace("file://", "").rstrip("/") for k, u in urls.items()}
        with xdisplay.Display(screen="1366x768x24") as display:
            w = Windows(s, build, display, args.png)
            untouched(w, urls["equilibrate"], folders["equilibrate"])
            numbers(w, urls["prepare"], folders["prepare"])
            prepare(w, urls["prepare"], folders["prepare"])
            later(w, urls, folders)
    finally:
        s.stop()
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
