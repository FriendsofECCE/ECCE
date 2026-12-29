#!/usr/bin/env python3
"""Tools > Add from SMILES... and Replace Group... through the Builder scene hook (#833).

Cysteine zwitterion from SMILES: 13 atoms, structure charge -1, the same
the chirality of L-cysteine; added beside an open structure
without overlap, as one undo step.  Replacing the methyl of dimethyl
sulfide by [*]C(=O)O keeps the S-C direction and leaves no close contacts.

Exit status 77 (skip) without Xvfb or the built Builder.
"""
import argparse
import math
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_edit_bugs_test as eb  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = eb.check
CYS = "[NH3+][C@@H](C[S-])C(=O)[O-]"


def dmsCar(path):
    """Dimethyl sulfide, C S C then six H, built by hand (no other program)."""
    u = (0.797, 0.604, 0.0)
    e1, e2 = (-0.604, 0.797, 0.0), (0.0, 0.0, 1.0)
    atoms = [("C", (1.45, 1.10, 0.0)), ("S", (0.0, 0.0, 0.0)),
             ("C", (-1.45, 1.10, 0.0))]
    for sx in (1, -1):
        c = atoms[0][1] if sx == 1 else atoms[2][1]
        for phi in (0, 120, 240):
            ph = math.radians(phi)
            d = [0.333 * u[k] * 1.0 + 0.943 * (math.cos(ph) * e1[k] + math.sin(ph) * e2[k])
                 for k in range(3)]
            d[0] *= sx
            atoms.append(("H", tuple(c[k] + 1.09 * d[k] for k in range(3))))
    counts = {}
    with open(path, "w") as f:
        f.write("!BIOSYM archive 3\nPBC=OFF\ndms\n!DATE Mon Oct 05 "
                "12:00:00 2026\n")
        for sym, (x, y, z) in atoms:
            n = counts[sym] = counts.get(sym, 0) + 1
            f.write("%-6s %14.9f %14.9f %14.9f XXXX 1      %-2s      %-2s"
                    "  0.000\n" % ("%s%d" % (sym, n), x, y, z, sym.lower(), sym))
        f.write("end\nend\n")


def storedCalcs(s, calcs):
    """Copies stored calculations into this session's local data; "open" is
    the first one again, marked as a doublet.  Returns their URLs."""
    folder = os.path.join(s.state, "fragments")
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    urls = {}
    first = next(iter(calcs.values()))
    for name, source in dict(calcs, open=first).items():
        shutil.copytree(source, os.path.join(folder, name), symlinks=True)
        urls[name] = "file://" + os.path.join(folder, name) + "/"
    meta = os.path.join(folder, "open", ".ecce-meta")
    with open(meta, "rb") as f:
        data = f.read()
    with open(meta, "wb") as f:
        f.write(data.replace(b"Singlet", b"Doublet"))
    return urls


def firstHydrogen(url):
    """The first hydrogen of a stored structure, as H<number>."""
    with open(os.path.join(url[7:], "Parameters", "chemsys.mvm")) as f:
        lines = f.read().split("atom_list:")[1].split("attr_list:")[0].split("\n")
    atoms = [l.split()[0] for l in lines if l.split()]
    return "H%d" % (atoms.index("H") + 1)


def dumps(text):
    out = []
    for m in re.finditer(r"BUILDER: atom (\d+) (\S+) (\S+) (\S+) (\S+)", text):
        if m.group(1) == "1":
            out.append([])
        out[-1].append((m.group(2),) +
                       tuple(float(m.group(k)) for k in (3, 4, 5)))
    return out


def dist(a, b):
    return math.sqrt(sum((a[k] - b[k]) ** 2 for k in range(3)))


def volume(p, centre, a, b, c):
    """Signed volume of the three substituents seen from the centre."""
    v = [[p[i][k] - p[centre][k] for k in range(3)] for i in (a, b, c)]
    return (v[0][0] * (v[1][1] * v[2][2] - v[1][2] * v[2][1])
            - v[0][1] * (v[1][0] * v[2][2] - v[1][2] * v[2][0])
            + v[0][2] * (v[1][0] * v[2][1] - v[1][1] * v[2][0]))


def white(name, args):
    """With --shots: a white background and a screen shot of the view."""
    return (["background 1 1 1", "wait 1500", "shot " + name]
            if args.shots else [])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--shots")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "smiles", {}, local=True, keep=args.keep)
    for exe in bo.GUI + ("autosym", "cleansym", "cleansym_cpp"):
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        dms = os.path.join(s.state, "dms.car")
        dmsCar(dms)

        # 1. The zwitterion into an empty Builder.
        text = eb.runBuilder(s, env, wrappers, "smiles1",
                             ["wait 3000", "smiles " + CYS] +
                             white("zwitterion", args) +
                             ["coords", "key viewer undo", "coords", "quit"],
                             args.shots, structure=None)
        d = dumps(text)
        ch = re.findall(r"BUILDER: smiles: (\S+) charge=(\S+)", text)
        if not check(len(d) == 1 and len(d[0]) == 13,
                     "zwitterion has 13 atoms (%s)" % [len(x) for x in d]):
            say("\n".join("      | " + l for l in text.splitlines()[-30:]))
            return 1
        check(ch and ch[0][0] == "done" and abs(float(ch[0][1]) + 1) < 1e-9,
              "structure charge is -1 (%s)" % ch)
        pos = [a[1:] for a in d[0]]
        # N=0, CA=1, CB=2, C=4 (heavy atoms in SMILES order).  The sign for
        # L-cysteine was checked once against Open Babel's own 3-D output.
        mine = volume(pos, 1, 0, 4, 2)
        check(mine > 0.5, "chirality at CA is L (volume %.2f)" % mine)
        forms = re.findall(r"BUILDER: formula=(\S*)", text)
        check(len(forms) == 2 and forms[0] == "H6C3NSO2-" and forms[1] == "",
              "undo removes the molecule in one step (%s)" % forms)

        if args.shots:
            for name, smi in (("alanine", "[NH3+][C@@H](C)C(=O)[O-]"),
                              ("cis-difluoroethene", "F/C=C\\F"),
                              ("cyclohexane", "C1CCCCC1"),
                              ("naphthalene", "c1ccc2ccccc2c1")):
                eb.runBuilder(s, env, wrappers, "shot-" + name,
                              ["wait 3000", "smiles " + smi] +
                              white(name, args) + ["quit"],
                              args.shots, structure=None)

        # The error of a refused SMILES leaves the status bar at the next success.
        text = eb.runBuilder(s, env, wrappers, "stale-error",
                             ["wait 3000", "smiles C(", "smiles CO", "quit"],
                             args.shots, structure=None)
        bar = re.findall(r"BUILDER: statusbar: ?(.*)", text)
        check(len(bar) == 2 and "Error" in bar[0] and not bar[1].strip(),
              "the status bar drops the error once a SMILES was added (%s)" % bar)
        check(bool(bar) and "Nothing was added" not in bar[0],
              "a refused SMILES leaves its reason in the status bar (%s)" % bar[:1])

        # Expanded valence (#1583): explicit single bonds to S, P and Xe, S=O
        # and a charged sulfate are settled; a radical still warns.
        hyper = ["FS(F)(F)(F)(F)F", "FP(F)(F)(F)F", "FS(F)(F)F", "F[Xe]F",
                 "[O-]S(=O)(=O)[O-]", "CS(C)=O", "[CH3]"]
        text = eb.runBuilder(s, env, wrappers, "hypervalent",
                             ["wait 3000"] + ["smiles " + x for x in hyper] +
                             ["quit"], args.shots, structure=None)
        parts = re.split(r"BUILDER: smiles: .*", text)
        if check(len(parts) == len(hyper) + 1,
                 "every hypervalent SMILES was added (%d)" % (len(parts) - 1)):
            for smi, part in zip(hyper, parts):
                # The log line comes before the "smiles:" line of its own
                # SMILES, the status bar echo after it, so only the former.
                warned = [l for l in part.splitlines()
                          if "BUILDER: message:" in l and "Not resolved" in l]
                if smi == "[CH3]":
                    check(warned, "%s: still reported as unresolved" % smi)
                else:
                    check(not warned, "%s: no unresolved warning (%s)"
                          % (smi, warned))

        # A flat molecule in an empty Builder is seen from its face (#564);
        # only the camera turns.  Not one with depth, nor beside other atoms.
        for name, smi, start, turns in (
                ("butadiene", "C=CC=C", None, True),
                ("benzene", "c1ccccc1", None, True),
                ("cyclohexane-view", "C1CCCCC1", None, False),
                ("beside", "C=CC=C", dms, False)):
            text = eb.runBuilder(s, env, wrappers, "face-" + name,
                                 ["wait 3000", "camerastate", "smiles " + smi,
                                  "camerastate"] + white("face-" + name, args) +
                                 ["coords", "quit"], args.shots, structure=start)
            d = dumps(text)
            back = [tuple(float(x) for x in m) for m in re.findall(
                r"BUILDER: camerastate .* back=(\S+?),(\S+?),(\S+)", text)]
            if not check(len(d) == 1 and len(back) == 2,
                         "%s: atoms and two views (%s)" % (name, back)):
                continue
            if turns:
                p = [a[1:] for a in d[0]]
                off = [max(abs(sum((q[k] - p[0][k]) * b[k] for k in range(3)))
                           for q in p) for b in back]
                check(off[1] < 0.3, "%s: every atom at the depth of the first, "
                      "within %.2f A (%.2f A in the old view)" % (name, off[1], off[0]))
            else:
                check(dist(back[0], back[1]) < 1e-4,
                      "%s: the view keeps its direction (%s)" % (name, back))

        # 2. Beside an open structure.
        text = eb.runBuilder(s, env, wrappers, "smiles2",
                             ["wait 3000", "coords", "smiles " + CYS, "coords",
                              "savestate", "key viewer undo", "coords", "quit"],
                             args.shots, structure=dms)
        d = dumps(text)
        # The first edit after opening marks the structure changed (#1137).
        st = re.findall(r"BUILDER: dirty=(\d) save_enabled=(\d)", text)
        check(st and st[0][0] == "1",
              "the first SMILES marks the structure changed (%s)" % st)
        if check(len(d) == 3 and len(d[0]) == 9 and len(d[1]) == 22 and
                 len(d[2]) == 9, "added beside: 9, 22, undone 9 atoms (%s)"
                 % [len(x) for x in d]):
            gap = min(dist(a[1:], b[1:]) for a in d[1][:9] for b in d[1][9:])
            check(gap > 2.0, "no overlap with the existing atoms (%.2f A)" % gap)
            check(all(dist(a[1:], b[1:]) < 1e-9 for a, b in zip(d[0], d[2])),
                  "undo restores the existing atoms")
            check(all(dist(a[1:], b[1:]) < 1e-9 for a, b in zip(d[0], d[1][:9])),
                  "the existing atoms did not move")

        # 3. Replace the methyl of dimethyl sulfide by COOH.
        text = eb.runBuilder(s, env, wrappers, "smiles3",
                             ["wait 3000", "coords", "select 1",
                              "replacegroup [*]C(=O)O"] +
                             white("replace", args) +
                             ["coords", "bondorders",
                              "key viewer undo", "coords", "quit"],
                             args.shots, structure=dms)
        d = dumps(text)
        if not check(len(d) == 3 and len(d[0]) == 9 and len(d[1]) == 9 and
                     len(d[2]) == 9, "replace: 9, 9, undone 9 atoms (%s)"
                     % [len(x) for x in d]):
            say("\n".join("      | " + l for l in text.splitlines()[-30:]))
            return 1
        before, after = d[0], d[1]
        syms = sorted(a[0] for a in after)
        check(syms == sorted("C C H H H H O O S".split()),
              "formula C2H4O2S (%s)" % "".join(syms))
        bonds = set()
        for m in re.finditer(r"BUILDER: bond (\d+)-(\d+) ", text):
            bonds.add((int(m.group(1)), int(m.group(2))))
        close = [(i, j) for i in range(9) for j in range(i + 1, 9)
                 if dist(after[i][1:], after[j][1:]) < 1.0 and
                 (i, j) not in bonds and (j, i) not in bonds]
        check(not close, "no non-bonded pair closer than 1.0 A (%s)" % close)
        # The dimethyl sulfide file is C S C: the methyl being replaced is atom 1.  The
        # Builder renumbers after the delete, so find S by symbol, the
        # kept methyl by its unchanged position, the new carbon as the
        # other carbon bonded to S.
        si = [k for k, a in enumerate(after) if a[0] == "S"][0]
        s0 = before[1][1:]
        old = before[0][1:]
        nb = [(j if i == si else i) for (i, j) in bonds if si in (i, j)]
        new = [after[k][1:] for k in nb if after[k][0] == "C" and
               dist(after[k][1:], before[2][1:]) > 1e-6]
        if check(len(new) >= 1, "S has a new carbon neighbour"):
            v1 = [old[k] - s0[k] for k in range(3)]
            v2 = [new[0][k] - s0[k] for k in range(3)]
            cos = sum(a * b for a, b in zip(v1, v2)) / (
                math.sqrt(sum(a * a for a in v1)) * math.sqrt(sum(a * a for a in v2)))
            check(cos > math.cos(math.radians(1.0)),
                  "the S-C direction is kept (cos %.5f)" % cos)
            ln = dist(s0, new[0])
            check(1.5 < ln < 2.1, "S-C length from the covalent radii (%.3f A)" % ln)
        check(all(dist(a[1:], b[1:]) < 1e-9 for a, b in zip(before, d[2])),
              "undo restores the structure")

        # 4. The two atoms of the bond select it too (#909); two atoms
        # that are not bonded change nothing.
        for tag, pick, replaced in (("pair", "S", True), ("apart", "C", False)):
            text = eb.runBuilder(s, env, wrappers, "smiles4" + tag,
                                 ["wait 3000", "select 1", "addelem " + pick,
                                  "replacegroup [*]C(=O)O"] +
                                 white("pair" + tag, args) + ["coords", "quit"],
                                 args.shots, structure=dms)
            d = dumps(text)
            if not check(len(d) == 1, "two atoms (%s): one dump" % tag):
                continue
            syms = sorted(a[0] for a in d[0])
            want = "C C H H H H O O S" if replaced else "C C H H H H H H S"
            if not check(syms == sorted(want.split()),
                         "two atoms (%s): %s" % (tag, "".join(syms))):
                say("\n".join("      | " + l for l in text.splitlines()[-25:]))

        # 5. Replace Group from the Structure Library (#866): the methyl of
        # dimethyl sulfide becomes phenyl, in one undo step.
        text = eb.runBuilder(s, env, wrappers, "smiles5",
                             ["wait 3000", "coords", "select 1",
                              "library Small_organic_molecules/Arenes Benzene",
                              "replacegrouplib"] +
                             white("lib", args) +
                             ["coords", "key viewer undo", "coords", "quit"],
                             args.shots, structure=dms)
        d = dumps(text)
        if check(len(d) == 3 and len(d[0]) == 9 and len(d[1]) == 16 and
                 len(d[2]) == 9, "library replace: 9, 16, undone 9 atoms (%s)"
                 % [len(x) for x in d]):
            syms = sorted(a[0] for a in d[1])
            check(syms == sorted("C C C C C C C H H H H H H H H S".split()),
                  "formula C7H8S (%s)" % "".join(syms))
            check(all(dist(a[1:], b[1:]) < 1e-9 for a, b in zip(d[0], d[2])),
                  "undo restores the structure")
        else:
            say("\n".join("      | " + l for l in text.splitlines()[-30:]))

        # 6. A part of another calculation (#866): its last geometry without a
        # hydrogen, in one undo step, with the warnings a charge and unpaired
        # electrons need.
        organic = os.path.join(REPO, "data", "client", "examples", "organic")
        urls = storedCalcs(s, {
            "acetone": os.path.join(organic, "keto-enol-tautomerism",
                                    "ecceqm-acetone_keto", "stored", "acetone_keto"),
            "complex": os.path.join(organic, "reactions", "orca-product_complex",
                                    "stored", "product_complex")})
        text = eb.runBuilder(s, env, wrappers, "smiles6",
                             ["wait 3000", "coords", "select 1",
                              "replacegroupcalc %s H5" % urls["acetone"]] +
                             white("calc", args) +
                             ["coords", "key viewer undo", "coords", "select 1",
                              "replacegroupcalc %s c4" % urls["acetone"], "coords",
                              "key viewer undo", "select 1",
                              "replacegroupcalc %s N5" % urls["acetone"],
                              "replacegroupcalc %s 5" % urls["open"],
                              "calcfragment %s 5 1" % urls["acetone"]] +
                             (["calcfragment %s 4 12" % urls["acetone"]]
                              if args.shots else []) + ["quit"],
                             args.shots, structure=dms)
        d = dumps(text)
        if check([len(x) for x in d] == [9, 14, 9, 11],
                 "calculation: 9, 14, undone 9, 11 atoms (%s)" % [len(x) for x in d]):
            new = d[1][5:]                       # S, CH3 and then the acetonyl
            syms = sorted(a[0] for a in new)
            check(syms == sorted("C O C C H H H H H".split()),
                  "the acetonyl group is added (%s)" % "".join(syms))
            heavy = [a for a in new if a[0] != "H"]
            check(abs(dist(heavy[0][1:], heavy[1][1:]) - 1.2102) < 1e-3,
                  "its C=O length is that of the last geometry (%.4f A)"
                  % dist(heavy[0][1:], heavy[1][1:]))
            sulfur = [a for a in d[1] if a[0] == "S"][0]
            near = min(dist(sulfur[1:], a[1:]) for a in heavy if a[0] == "C")
            check(1.6 < near < 2.0, "the new S-C bond is %.3f A" % near)
            close = min(dist(a[1:], b[1:]) for a in d[1][:5] for b in new if a is not sulfur)
            check(close > 1.8, "no close contact with the rest (%.2f A)" % close)
            check(all(dist(a[1:], b[1:]) < 1e-9 for a, b in zip(d[0], d[2])),
                  "undo restores the structure")
        else:
            say("\n".join("      | " + l for l in text.splitlines()[-30:]))
        res = re.findall(r"BUILDER: replacegroupcalc: (\w+)", text)
        check(res == ["done", "done", "refused", "done"],
              "a wrong atom name is refused (%s)" % res)
        check("unpaired electrons (spin multiplicity 2)" in text,
              "unpaired electrons give a warning")
        m = re.search(r"BUILDER: calcfragment: (.*) size=(\d+)x(\d+)", text)
        check(m and "Left out (dashed): H5." in m.group(1) and "joined at C3" in m.group(1),
              "a click in the picture chooses H5 (%s)" % (m and m.group(1)))
        check(m and int(m.group(2)) <= 1300 and int(m.group(3)) <= 700,
              "the window fits a small screen")

        text = eb.runBuilder(s, env, wrappers, "smiles7",
                             ["wait 3000", "select 1",
                              "replacegroupcalc %s %s" % (urls["complex"], firstHydrogen(urls["complex"])),
                              "quit"], args.shots, structure=dms)
        check(re.search(r"replacegroupcalc note: .*charge -1", text),
              "a charged calculation gives a warning")

    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
