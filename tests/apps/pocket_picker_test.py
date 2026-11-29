#!/usr/bin/env python3
"""The binding-pocket picker driven through the Builder script hooks (#1320).

1IEP chain A with imatinib is a Vina calculation.  `pockets` runs the search
and opens the picker (row 1 preselected, nothing applied), `pockets select N`
is a row click, `pockets use` the "Use for search box" button.  The box must
stay automatic until the button and then sit on the selected row's pocket.

    tests/apps/pocket_picker_test.py [--build build-cmake] [--pdb 1iep.pdb] [--keep]

Exit status 77 (skip) without Xvfb, the PDB entry or the build.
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
import checks  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402
from vina_viewer_test import complexPdb  # noqa: E402

MAX_HIGHLIGHT_ATOMS = 200   # 14 residues x ~14 atoms; the old whole lining was ~450
MAX_MAGENTA = 10 ** 9       # set from the measured counts
CHECKS = checks.Checks(11, "pocket picker")
check = CHECKS


def ligandCentroid(pdb):
    xyz = [(float(l[30:38]), float(l[38:46]), float(l[46:54])) for l in open(pdb)
           if l.startswith("HETATM") and l[17:20] == "STI" and l[21] == "A"]
    return [sum(p[k] for p in xyz) / len(xyz) for k in range(3)]


def magenta(path):
    """Viewer pixels of the pocket marker's magenta (opaque dots, or the see-through
    ball over atoms); the selected lining atoms are the same hue, so this counts both."""
    from PIL import Image
    import numpy
    img = Image.open(path)
    box = bo.viewerBox(img)
    if box is None:
        return -1
    p = numpy.asarray(img.convert("RGB").crop(box)).astype(int)
    r, g, b = p[..., 0], p[..., 1], p[..., 2]
    return int(((r > 120) & (b > 90) & (g < 0.55 * r) & (g < 0.7 * b) & (abs(r - b) < 0.45 * r)).sum())


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--pdb", default=os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb"))
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--png", help="keep the pictures of pockets 1, 2 and 3 here")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    if not os.path.exists(args.pdb):
        harness.skip("the PDB entry %s is not here" % args.pdb)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "pocketpicker", {"Vina": shutil.which("vina") or "/bin/true"},
                        local=True, keep=args.keep)
    for exe in bo.GUI:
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
    cplx = os.path.join(work, "1iep-a.pdb")
    complexPdb(args.pdb, cplx)
    want = ligandCentroid(args.pdb)

    os.makedirs(os.path.join(s.state, "png"), exist_ok=True)
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return CHECKS.report()
        name = "pocketpicker-%d" % int(time.time())
        stub = os.path.join(work, name + ".vinain")
        open(stub, "w").write("# placeholder\n")
        url, out = s.create(name, "vina_es", stub, "vina.vinain", rundir,
                            extra=("procs=2", "code=Vina", "pdb=" + cplx))
        if not check(url is not None, "calculation created"):
            say(out)
            return CHECKS.report()
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita"})
        text, _shots = bo.runScript(
            s, display, env, wrappers, ["-context", url],
            ["wait 8000",
             "vinaboxinfo",
             "pockets",
             "wait 2000",
             "shot p1",
             "pockets select 2",
             "wait 2000",
             "shot p2",
             "pockets select 3",
             "wait 2000",
             "shot p3",
             "vinaboxinfo",
             "pockets select 99",
             "pockets select 2",
             "vinaboxinfo",
             "pockets use",
             "vinaboxinfo",
             "quit"], os.path.join(s.state, "png"), "pocketpicker")
        for line in text.splitlines():
            if "ECCE_BUILDER_SCRIPT: " in line and ("pockets" in line or "vinabox" in line):
                say("    " + line.strip()[:300])
        lines = re.findall(r"ECCE_BUILDER_SCRIPT: pockets(?: select \d+| use)?: (.*)", text)
        first = lines[0] if lines else ""
        m = re.match(r"rows=(\d+) selected=(\d+) ; (.*) ; highlighted=(\d+) use=(\d)", first)
        check(bool(m) and int(m.group(1)) >= 2,
              "the picker lists at least two pockets (none found fails): %s" % first[:60])
        rows = m.group(3).split(" ; ") if m else []
        vol = [int(re.match(r"#\d+ volume (\d+)", r).group(1)) for r in rows if re.match(r"#\d+ volume (\d+)", r)]
        check(len(vol) == len(rows) >= 1 and len(rows) <= 5, "one row per pocket, at most five")
        check(bool(m) and m.group(2) == "1" and int(m.group(4)) > 0,
              "pocket 1 is preselected and its lining is highlighted")
        # Only the residues facing the cavity are drawn: the whole lining (58 residues,
        # about 450 atoms on 1IEP) buries it in magenta.
        check(bool(m) and 0 < int(m.group(4)) <= MAX_HIGHLIGHT_ATOMS,
              "few atoms are highlighted for pocket 1: %s (at most %d)" % (m.group(4) if m else "?", MAX_HIGHLIGHT_ATOMS))
        check(bool(m) and not re.search(r"lining (CL|NA|ZN|MG)\d", m.group(3)),
              "a lining list does not lead with an ion")
        lists = [re.search(r"centre (\S+ \S+ \S+) lining", r) for r in (m.group(3).split(" ; ") if m else [])]
        cs = [x.group(1) for x in lists if x]
        check(len(cs) == len(set(cs)), "no two rows are the same pocket")
        check(bool(m) and m.group(5) == "1", "the use-for-box button is enabled for Vina")
        info = re.findall(r"vinaboxinfo: drawn=(\d) auto=(\d) centre (\S+) (\S+) (\S+) size", text)
        check(len(info) == 4 and info[0][1] == "1" and info[1][1] == "1" and info[2][1] == "1",
              "the box stays automatic until the button is pressed")
        bad = re.findall(r"pockets select 99: (.*)", text)
        check(bool(bad) and bad[0].startswith("FAIL: there is no pocket 99"),
              "a row that does not exist fails")
        sel2 = [l for l in lines if l.startswith("rows=") and " selected=2 " in l]
        check(bool(sel2), "selecting row 2 makes it the selected one")
        if sel2 and len(info) == 4 and len(rows) >= 2:
            want = [float(v) for v in re.match(r"#2 .* centre (\S+) (\S+) (\S+) ", rows[1]).groups()]
            got = [float(v) for v in info[3][2:5]]
            check(info[3][1] == "0" and max(abs(got[k] - want[k]) for k in range(3)) < 0.3,
                  "after the button the box is on pocket 2: %s vs %s" % (got, want))
        else:
            check(False, "the box sits on pocket 2")
        # What the user sees: the pocket is drawn (magenta is in no atom's
        # colour), and a different pocket is a different picture.
        shots = {n: os.path.join(s.state, "png", "pocketpicker-%s.png" % n) for n in ("p1", "p2", "p3")}
        if args.png:
            os.makedirs(args.png, exist_ok=True)
            for n, f in shots.items():
                if os.path.exists(f):
                    shutil.copy(f, os.path.join(args.png, "pocket-%s.png" % n))
        check(all(os.path.exists(f) for f in shots.values()), "three pictures were taken")
        if all(os.path.exists(f) for f in shots.values()):
            for n, f in shots.items():
                m = magenta(f)
                check(m > 300, "pocket %s is visible as marker pixels: %d" % (n[1], m))
                check(m < MAX_MAGENTA, "pocket %s does not drown the cavity in magenta: %d (below %d)" % (n[1], m, MAX_MAGENTA))
            for a, b in (("p1", "p2"), ("p1", "p3"), ("p2", "p3")):
                d = bo.differs(shots[a], shots[b])
                check(d > 3000, "%s and %s are different pictures: %d pixels differ" % (a, b, d))
        # A structure that is not a Vina calculation has no search box.
        stub2 = os.path.join(work, name + ".mop")
        open(stub2, "w").write("# placeholder\n")
        url2, out2 = s.create(name + "m", "mopac_es", stub2, "mopac.mop", rundir,
                              extra=("procs=2", "code=MOPAC", "pdb=" + cplx))
        if check(url2 is not None, "a non-Vina calculation created"):
            text2, _ = bo.runScript(s, display, env, wrappers, ["-context", url2],
                                    ["wait 8000", "pockets", "pockets use", "quit"],
                                    os.path.join(s.state, "png"), "pocketnovina")
            l2 = re.findall(r"ECCE_BUILDER_SCRIPT: pockets: (.*)", text2)
            check(bool(l2) and l2[0].rstrip().endswith("use=0"),
                  "the search-box button is disabled for a non-Vina calculation: %s" % (l2[0][-30:] if l2 else "no picker"))
            check("pockets use: FAIL" in text2, "pressing it anyway fails")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    return CHECKS.report()


if __name__ == "__main__":
    sys.exit(main())
