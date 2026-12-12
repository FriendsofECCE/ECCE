#!/usr/bin/env python3
"""Vina docking made in the Calculation Editor, box and poses in the Builder (#455).

1IEP chain A with imatinib (STI) is stored as a Vina calculation.  The
Builder's Docking Box Around Selection sets the box from the selected ligand
and draws it; the Calculation Editor, driven through ECCE_TEST_CALCED, takes
the box, sets the ligand and the search and saves, so the run type and the
deck are the editor's own.  The run goes through Launch.  The Builder then
opens the Poses panel: Vina score label, no Boltzmann population, one
thumbnail per pose, the pocket view, the box drawn; the window is
photographed on a white background.

    tests/apps/vina_viewer_test.py [--build build-cmake] [--pdb 1iep.pdb]
                                   [--png DIR] [--keep]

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
from harness import say  # noqa: E402

failures = []


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def shifted(line, dx):
    return line[:30] + "%8.3f" % (float(line[30:38]) + dx) + line[38:]


def complexPdb(pdb, out, displace=0.0):
    """Chain A protein then the STI ligand; returns the ligand's atom range.
    displace moves the ligand that many A along x (the input position only)."""
    rec, lig = [], []
    for line in open(pdb):
        if len(line) < 22 or line[21] != "A":
            continue
        if line.startswith("ATOM"):
            rec.append(line)
        elif line.startswith("HETATM") and line[17:20] == "STI":
            lig.append(line)
    centre = [sum(float(l[30 + 8 * k:38 + 8 * k]) for l in lig) / len(lig) for k in range(3)]
    if displace:
        lig = [shifted(l, displace) for l in lig]
    with open(out, "w") as f:
        f.writelines(rec + lig + ["END\n"])
    return len(rec) + 1, len(rec) + len(lig), centre


def ask(cmdfile, logpath, proc, cmd, asked, seconds=180):
    with open(cmdfile, "a") as handle:
        handle.write(cmd + "\n")
    asked[cmd] = asked.get(cmd, 0) + 1
    want = "ECCE_TEST_CALCED: %s: " % cmd
    end = time.time() + seconds
    while time.time() < end and proc.poll() is None:
        seen = 0
        for line in open(logpath, errors="replace"):
            if line.startswith(want):
                seen += 1
                if seen == asked[cmd]:
                    return line[len(want):].strip()
        time.sleep(0.5)
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    # As the other app tests: an offload host's build is not build-cmake,
    # and without this the run silently skips there instead of testing.
    ap.add_argument("--build", default=os.environ.get(
        "ECCE_TEST_BUILD", os.path.join(REPO, "build-cmake")))
    ap.add_argument("--pdb", default=os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb"))
    ap.add_argument("--case", choices=("redock", "displaced"), default="redock",
                    help="redock: the ligand comes in at its crystal position; displaced: "
                         "it is moved out of a hand-set search box (#1294)")
    ap.add_argument("--png")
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

    s = harness.Session(build, "vinaview", {"Vina": shutil.which("vina")},
                        local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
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
    cplx = os.path.join(work, "1iep-a.pdb")
    displaced = args.case == "displaced"
    first, last, site = complexPdb(args.pdb, cplx, 60.0 if displaced else 0.0)
    ligand = "%d-%d" % (first, last)
    say("  ligand atoms %s" % ligand)

    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        name = "imatinib-%d" % int(time.time())
        stub = os.path.join(work, name + ".vinain")
        open(stub, "w").write("# placeholder; the editor writes the real deck\n")
        url, out = s.create(name, "vina_es", stub, "vina.vinain", rundir,
                            extra=("procs=2", "code=Vina", "pdb=" + cplx))
        if not check(url is not None, "calculation created"):
            say(out)
            return 1

        cmdfile = os.path.join(s.state, "calced.cmd")
        open(cmdfile, "w").close()
        logpath = os.path.join(s.state, "calced.log")
        asked = {}
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "ECCE_TEST_CALCED": cmdfile,
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        with open(logpath, "w") as log:
            proc = subprocess.Popen([os.path.join(wrappers, "ecce-calced"),
                                     "-context", url], env=env,
                                    cwd=os.path.join(s.home, "bin"),
                                    stdout=log, stderr=subprocess.STDOUT,
                                    start_new_session=True)
            try:
                time.sleep(12)
                say("    runtype -> %s" % ask(cmdfile, logpath, proc,
                                              "runtype Docking (Vina)", asked))
                # Choosing the run type starts a values-only dialog whose batch of
                # every widget's default arrives asynchronously and overwrites what
                # `detail` set meanwhile (BoxAuto back to 1).  Wait for it to land.
                landed = ""
                for _ in range(60):
                    landed = ask(cmdfile, logpath, proc, "details ES.Runtype.Vina.BoxAuto", asked, 30) or ""
                    if "ES.Runtype.Vina.BoxAuto=" in landed:
                        break
                    time.sleep(1)
                check("ES.Runtype.Vina.BoxAuto=" in landed,
                      "the run type dialog's values reached the editor: " + landed)
                # #1421: the Chemical System box must show the structure, not
                # a blank square.
                # The picture is rendered by another process and published
                # back, so give it a moment to arrive.
                thumb, ink = "", None
                for _ in range(30):
                    thumb = ask(cmdfile, logpath, proc, "thumbinfo", asked) or ""
                    ink = re.search(r"ink=(\d+)", thumb)
                    if ink and int(ink.group(1)) > 0:
                        break
                    time.sleep(2)
                check(bool(ink) and int(ink.group(1)) > 0,
                      "the Chemical System box draws the structure (#1421): " +
                      (thumb or "no answer"))
                time.sleep(3)
                # displaced: a box on the real site, which the input ligand is not in.
                boxset = (("ES.Runtype.Vina.BoxAuto", "0"),
                          ("ES.Runtype.Vina.BoxCenterX", "%.1f" % site[0]),
                          ("ES.Runtype.Vina.BoxCenterY", "%.1f" % site[1]),
                          ("ES.Runtype.Vina.BoxCenterZ", "%.1f" % site[2]),
                          ("ES.Runtype.Vina.BoxSizeX", "26"),
                          ("ES.Runtype.Vina.BoxSizeY", "26"),
                          ("ES.Runtype.Vina.BoxSizeZ", "26")) if displaced else (
                          ("ES.Runtype.Vina.BoxAuto", "1"),)
                for key, val in (("ES.Runtype.Docking.LigandAtoms", ligand),) + boxset + (
                                 ("ES.Runtype.Vina.BoxMargin", "5"),
                                 ("ES.Runtype.Vina.Exhaustiveness", "4"),
                                 ("ES.Runtype.Vina.NumPoses", "4"),
                                 ("ES.Runtype.Vina.Seed", "7")):
                    ask(cmdfile, logpath, proc, "detail %s %s" % (key, val), asked)
                held = ask(cmdfile, logpath, proc, "details ES.Runtype.Vina.Box", asked) or ""
                say("    box held before Save: " + held)
                if displaced and "BoxAuto=0" not in held:
                    check(False, "the manual box was lost before Save: " + held)
                    return 1
                say("    save -> %s" % ask(cmdfile, logpath, proc, "save", asked, 300))
                ask(cmdfile, logpath, proc, "quit", asked, 60)
            finally:
                if proc.poll() is None:
                    try:
                        os.killpg(proc.pid, 15)
                        proc.wait(timeout=20)
                    except (OSError, subprocess.TimeoutExpired):
                        pass
        def stored(fname):
            for root, _dirs, files in os.walk(s.localData()):
                if fname in files and name in root:
                    return open(os.path.join(root, fname), errors="replace").read()
            return ""
        deck = stored("vina.vinain")
        if displaced:
            # The box must really be the manual one, or this fixture tests nothing.
            say("    deck box: " + " ".join(re.findall(r"^(?:center_\w|size_\w|#\| BOX_AUTO)\S*\s*=?\s*\S+", deck, re.M)))
            # The flag alone is not the box: #1367 reached the deck with
            # BOX_AUTO=0 and a 20 A cube at the origin, so the values the
            # dialog was given must be compared, at ai.vina's %.1f rounding.
            want = dict((k.rsplit(".", 1)[-1], float(v)) for k, v in boxset)
            got = dict((m.group(1), float(m.group(2))) for m in
                       re.finditer(r"^(center_[xyz]|size_[xyz])\s*=\s*(\S+)", deck, re.M))
            fields = (("BoxCenterX", "center_x"), ("BoxCenterY", "center_y"),
                      ("BoxCenterZ", "center_z"), ("BoxSizeX", "size_x"),
                      ("BoxSizeY", "size_y"), ("BoxSizeZ", "size_z"))
            same = all(key in got and abs(got[key] - want[name]) <= 0.05
                       for name, key in fields)
            if not check("#| BOX_AUTO=0" in deck and same,
                         "the manual box reached the deck\n"
                         "      set:  " +
                         " ".join("%s=%.1f" % (key, want[name]) for name, key in fields) +
                         "\n      deck: " +
                         " ".join("%s=%s" % (key, got.get(key, "<missing>")) for _n, key in fields) +
                         "\n      held before Save: " + held):
                return 1
        check("center_x" in deck and "ligand" in deck,
              "the editor's Save wrote a real Vina config")
        check(re.search(r"^#\| RECEPTOR_ATOMS=1-\d+", deck, re.M) is not None and
              "#| LIGAND_ATOMS=%s\n" % ligand in deck,
              "receptor and ligand atoms are ranges in the deck")
        structure = stored("vina.vinafrag")
        check(re.search(r"^num_atoms:\s+%d$" % last, structure, re.M) is not None and
              structure.count("\n") > last, "the structure is stored as vina.vinafrag")

        rc, out = s.launch(url)
        check(rc == 0, "Launch ran to the end")
        # Launch copies the deck to its cache and stores that copy back.
        check(stored("vina.vinain") == deck, "Launch stored the deck back unchanged")
        state = s.waitState(url, seconds=2400)
        if not check(state == "completed", "reached completed (last: %s)" % state):
            say(s.driver("reason", url)[1])
            return 1
        time.sleep(3)
        props = s.props(url)
        check("POSESCORE" in props and "GEOMTRACE" in props,
              "poses and frames stored: " + " ".join(props))

        benv = dict(env)
        benv.pop("ECCE_TEST_CALCED", None)
        text, shots = bo.runScript(
            s, display, benv, wrappers, ["-context", url],
            ["wait 8000",
             "background 1 1 1",
             "poses info",
             "poses rmsdinfo",
             "poses contacts 1",
             "poses select 1",
             "vinaboxinfo",
             "selectatoms " + ligand,
             "vinabox 5",
             "vinaboxinfo",
             "poses pocket off",
             "poses pocket on",
             "wait 3000",
             "selection",
             "poses info",
             "poses contactcells",
             "poses note",
             "poses ligand",
             # The note under the table must follow the selection (#1406).
             # A selection made while another is still being applied is
             # retried on a timer, so each one is given time to land.
             "poses select 1",
             "wait 1500",
             "poses refnote",
             "poses select 2",
             "wait 1500",
             "poses refnote",
             "poses refnotetips",
             # New Calculation from Selected takes the ligand alone (#1408).
             "poses newcalc 1",
             "poses thumb 1 " + os.path.join(png, "pose1.png"),
             "shot pocket",
             "poses pocket off",
             "quit"], png, "vina",
            {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Poses"})
        for line in text.splitlines():
            if "poses info:" in line or "vinabox" in line or "selectatoms" in line:
                say("    " + line.strip()[:200])
        infos = re.findall(r"poses info: (.*)", text)
        check("no property panel named" not in text, "the Builder offers a Poses panel")
        check(bool(infos) and "population=0" in infos[0],
              "no Boltzmann population column for Vina")
        check(bool(infos) and "Vina score" in infos[0],
              "the score column is labelled Vina score")
        # The displaced case docks into empty space by design: no pocket to show.
        if len(infos) > 1 and not displaced:
            thumbs = int(re.search(r"thumbs=(\d+)", infos[-1]).group(1))
            check(thumbs > 0, "%d pose thumbnails rendered" % thumbs)
            rh = int(re.search(r"rowheight=(\d+)", infos[-1]).group(1))
            check(rh >= 56, "table rows fit the 56 px thumbnail (row height %d px, #1001)" % rh)
            pocket = re.search(r"ligand=(\d+) pocket=(\d+) hidden=(\d+)", infos[-1])
            check(bool(pocket) and int(pocket.group(2)) > 0 and int(pocket.group(3)) > 0,
                  "pocket view: %s" % (pocket.group(0) if pocket else "absent"))
            # Bonds must follow their atoms into the Pocket and Ligand styles,
            # or the pocket draws as bare atoms.
            bonds = re.search(r"bonds=(\d+)/(\d+)", infos[-1])
            check(bool(bonds) and int(bonds.group(1)) > 0 and int(bonds.group(2)) > 0,
                  "pocket view draws bonds: ligand/pocket %s" % (
                      "/".join(bonds.groups()) if bonds else "absent"))
            # The camera frames the pocket and the box, not the hidden receptor.
            fit = re.search(r"fit=([\d.]+)", infos[-1])
            check(bool(fit) and 0 < float(fit.group(1)) < 60,
                  "pocket view framed: %s A across" % (fit.group(1) if fit else "absent"))
        # The pocket view uses the selection to style its atoms; what it
        # leaves must be what the view draws (#1359).
        sel = re.search(r"BUILDER: selection atoms=(\d+) bonds=\d+ drawn=(\d+)", text)
        check(bool(sel) and sel.group(1) == sel.group(2),
              "after the pocket view the selection is drawn: atoms/drawn %s" % (
                  "/".join(sel.groups()) if sel else "absent"))
        lig = re.findall(r"poses ligand: (.*)", text)
        check(bool(lig) and lig[-1] == "atoms=%s route=stored field" % ligand,
              "the panel's ligand is the stored Ligand atoms field: " + str(lig))
        count = infos[-1].count(" ; ") if infos else 0
        named = [re.search(r"Contacts of pose (\d+)", n) for n in
                 re.findall(r"poses refnote: (.*)", text)]
        named = [m.group(1) if m else "none" for m in named]
        wanted = ["1", "2"][:max(1, min(2, count))]
        check(named[:len(wanted)] == wanted,
              "the note under the table names the pose selected now (#1406): "
              "selected %s, note named %s" % (wanted, named))
        # The Contacts cell is cut to the column, never mid-name, and says how
        # many residues it left out (#1418).
        cells = re.findall(r"poses contactcells: (.*)", text)
        con1 = re.findall(r"poses contacts 1: (.*)", text)
        colm = re.search(r"col=(\d+)", cells[-1]) if cells else None
        check(bool(colm), "the Contacts column answers its width (#1418): %s" %
              (cells[-1] if cells else "no answer"))
        if colm and con1 and "residues=" in con1[0]:
            full = con1[0].split("residues=", 1)[1].split(" ; ")[0].strip().split()
            drawn = [e.strip() for e in cells[-1].split(" ; ")[1:]]
            cell1 = [d.split(" ", 1)[1] for d in drawn
                     if d.split(" ", 1)[0] == "1" and " " in d][:1]
            shown = cell1[0].split() if cell1 else []
            more = 0
            if shown and shown[-1].startswith("+"):
                more = int(shown.pop()[1:])
            check(bool(shown) and shown == full[:len(shown)] and
                  len(shown) + more == len(full),
                  "the Contacts cell is whole residues plus a count of the rest "
                  "(#1418): %r of %d, col=%s" %
                  (cell1[0] if cell1 else "none", len(full), colm.group(1)))
            check(more > 0 or len(shown) == len(full),
                  "a cut cell says how many it left out (#1418): %r" %
                  (cell1[0] if cell1 else "none"))
        # The note is labelled lines, not a run-on paragraph, and the long
        # explanations sit in the tooltips instead of the panel (#1417).
        noteLine = re.findall(r"poses refnote: (.*)", text)[-1]
        parts = [p.strip() for p in noteLine.split(" | ")]
        check(len(parts) >= 3 and all(re.match(r"^[A-Z][^:]{0,32}: \S", p) for p in parts),
              "the note is short labelled lines (#1417): %r" % parts)
        check(any(p.startswith("Marks: ") for p in parts) and
              any(p.startswith("RMSD to input: ") for p in parts),
              "the legend and the RMSD caveat each have their own line: %r" % parts)
        tips = re.findall(r"poses refnotetips: (.*)", text)
        check(bool(tips) and "formal charge" in tips[-1] and
              "formal charge" not in noteLine,
              "the long explanations moved into the tooltips (#1417): %s" %
              (tips[-1] if tips else "no tooltips"))
        notes = re.findall(r"poses note: (.*)", text)
        energy_range = re.search(r"^energy_range\s*=\s*(\S+)", deck, re.M).group(1)
        modes = re.search(r"^num_modes\s*=\s*(\S+)", deck, re.M).group(1)
        expected = "%d %s within %s kcal/mol of the best (Vina keeps at most %s)" % (
            count, "pose" if count == 1 else "poses", energy_range, modes)
        check(bool(notes) and notes[-1] == expected, "pose retention note: " + str(notes))
        thumb = os.path.join(png, "pose1.png")
        raw = subprocess.check_output(["convert", thumb, "-depth", "8", "rgb:-"])
        pixels = list(zip(raw[0::3], raw[1::3], raw[2::3]))
        foreground = [(i % 72, i // 72) for i, c in enumerate(pixels) if min(c) < 220]
        span = (max(x for x, y in foreground) - min(x for x, y in foreground),
                max(y for x, y in foreground) - min(y for x, y in foreground)) if foreground else (0, 0)
        #  The colour count only has to rule out a flat ball; the span and the
        #  foreground fraction are what catch an empty or filled thumbnail.
        #  It was > 20 and a real pose measured exactly 20, so it failed on the
        #  antialiasing of one orientation rather than on anything being wrong.
        check(displaced or len(set(pixels)) > 12 and 18 < span[0] < 70 and 12 < span[1] < 54
              and len(foreground) < len(pixels) * 0.6,
              "ligand thumbnail: %d colours, span %s, %d foreground pixels" % (
                  len(set(pixels)), span, len(foreground)))
        box = re.findall(r"vinaboxinfo: (.*)", text)
        check(bool(box) and box[0].startswith("drawn=1"),
              "the search box is drawn: %s" % (box[0] if box else "absent"))
        # The box of a finished run is the deck's, in the shown pose's frame
        # (#1001): every ligand atom of the pose lies inside it.
        inside = re.search(r"ligand_inside=(\d+)/(\d+)", box[0]) if box else None
        check(displaced or bool(inside) and inside.group(1) == inside.group(2) != "0",
              "the drawn box contains the pose's ligand: %s" % (
                  inside.group(0) if inside else "absent"))
        # Per-pose table (#1294).  A step that does nothing must fail, not pass
        # (#1350, #1361): the hook answering at all is itself a check, and the
        # number of checks that ran is compared with the number expected.
        ran = 0
        info = re.findall(r"poses rmsdinfo: (.*)", text)
        ran += check(len(info) == 1, "poses rmsdinfo answered once: " + str(info))
        check("unknown command" not in text and "bad vina command" not in text,
              "no script line was skipped as an unknown command")
        rows = [r.split() for r in (info[0].split(" ; ")[1:] if info else [])]
        poses = len(re.findall(r" ; \d+ \|", infos[0])) if infos else 0
        ran += check(poses > 0 and len(rows) == poses,
                     "an RMSD cell for each of the %d poses (%d)" % (poses, len(rows)))
        if displaced:
            reason = "the ligand's input position is not in the search box"
            ran += check(bool(info) and "reference=no" in info[0] and
                         "why=" + reason + " heavy=" in info[0],
                         "displaced ligand: reference=no with the exact reason")
            ran += check(bool(rows) and all(r[1] == "\u2014" for r in rows),
                         "an em dash in every row, none blank or a number")
        else:
            ran += check(bool(info) and "reference=yes" in info[0],
                         "redocking: reference=yes: " + (info[0][:120] if info else "absent"))
            pose1 = re.search(r"pose1=([\d.]+)", info[0]) if info else None
            ran += check(bool(pose1) and float(pose1.group(1)) < 2.0,
                         "pose 1 is within 2.0 A of the input, in place: %s" % (
                             pose1.group(1) if pose1 else "absent"))
            ran += check(bool(rows) and all(re.fullmatch(r"\d+\.\d+", r[1]) for r in rows),
                         "a number in every row")
        con = re.findall(r"poses contacts 1: (.*)", text)
        # A pose docked into empty space legitimately has no receptor contacts
        # (#1367), so only the redocked case requires a non-zero count; both
        # still have to report the count at all.
        labelled = re.search(r"labelled=(\d+) of (\d+) contacting", con[0]) if con else None
        ran += check(bool(labelled) and (displaced or int(labelled.group(1)) > 0),
                     "contacts reported with the truncation visible: " + (con[0][:100] if con else "absent"))
        # #1295: the panel derives the ligand's charges from the stored bonding, so
        # the hook must say either a count or why not (never a silent 0).
        sbt = re.search(r"saltbridges=(\d+|unjudged)", con[0]) if con else None
        ran += check(bool(sbt) and (sbt.group(1) != "unjudged" or
                                    "salt bridges could not be judged (" in con[0]),
                     "salt bridges reported as a count, or unjudged with the reason: " +
                     (con[0][-160:] if con else "absent"))
        # #1408: a new calculation from a pose is of the ligand alone, with a
        # charge and multiplicity of its own; the whole complex cannot run.
        plan = re.findall(r"poses newcalc 1: (.*)", text)
        made = re.search(r"ligand atoms=(\d+) of (\d+) charge=0 multiplicity=([12])",
                         plan[0]) if plan else None
        ligandAtoms = last - first + 1
        ran += check(bool(made) and int(made.group(1)) == ligandAtoms and
                     int(made.group(2)) > ligandAtoms,
                     "a new calculation from pose 1 is the %d ligand atoms alone: %s"
                     % (ligandAtoms, plan[0] if plan else "absent"))
        check(ran == (7 if displaced else 8),
              "all %d pose-table checks ran (%d)" % (7 if displaced else 8, ran))
        check("pocket" in shots, "the window was photographed")
        if "pocket" in shots:
            say("  screenshot: %s" % shots["pocket"])
        check("segmentation" not in text.lower(), "no crash in the Builder log")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
