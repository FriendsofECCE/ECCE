#!/usr/bin/env python3
"""minff_topology.py against atomipy (#1167): the unit cells of third_party/minff
and structures with substitutions, water, ions, broken edges and missing atoms.

    minerals_test.py            against atomipy itself (SKIP without numpy or tqdm)
    minerals_test.py --stored   against its stored output, numpy and atomipy hidden
    minerals_test.py --make     writes that output, minerals_reference.json.xz

Types, charges, masses and the lists of bonds and angles are equal; so are the
numbers, but for the cases in ONE_OFF, the last digit and the sign of a zero.  Above 179 degrees one
step of the single precision in which atomipy takes a cosine is up to 0.02
degrees, and there its result depends on the processor."""
import contextlib
import glob
import io
import json
import lzma
import os
import random
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
CELLS = os.path.join(ROOT, "third_party", "minff", "unit_cells")
CIFS = os.path.join(ROOT, "tests", "fixtures", "cif")
STORED = os.path.join(HERE, "minerals_reference.json.xz")
fails = 0


class Hidden:
    """numpy and atomipy cannot be imported, though they may be installed."""
    def find_spec(self, name, path=None, target=None):
        if name.split(".")[0] in ("numpy", "atomipy", "tqdm", "scipy"):
            raise ImportError(name + " is not to be used")
        return None


if "--stored" in sys.argv:
    sys.meta_path.insert(0, Hidden())
import ecce_minerals      # noqa: E402
import minff_topology as mt      # noqa: E402


def check(ok, what):
    global fails
    print(("ok    " if ok else "FAIL  ") + what)
    fails += not ok


# ------------------------------------------------------------- structures

def cell(part):
    return [p for p in sorted(glob.glob(os.path.join(CELLS, "*.pdb")))
            if os.path.basename(p).startswith(part)][0]


def gro(atoms, box):
    lines = ["%5d%-5s%5s%5d%8.3f%8.3f%8.3f" % (a[0], a[1], a[2], i, *a[3])
             for i, a in enumerate(atoms, 1)]
    return "test\n%d\n%s\n%s\n" % (len(atoms), "\n".join(lines),
                                   "".join("%10.5f" % v for v in box))


def layer(part, times, wider=0.0, higher=0.0):
    atoms, box = ecce_minerals.import_structure(cell(part))
    ecce_minerals.set_elements(atoms)
    atoms, box = ecce_minerals.replicate(atoms, box, times)
    box = [v / 10 for v in ecce_minerals._normalize(box)[0]]
    box[0] += wider
    box[2] += higher
    return [(1, "MIN", a["type"][:5], (a["x"] / 10, a["y"] / 10, a["z"] / 10)) for a in atoms], box


def structures():
    """{name: .gro text}, stored with the reference so that all runs read the same."""
    made = {}
    for part in ("Kaolinite", "Pyrophyllite_trans", "Muscovite", "Brucite"):
        clay, box = layer(part, [4, 3, 1], higher=1.5)
        top = max(a[3][2] for a in clay)
        spots = [(0.3 + 0.5 * i, 0.3 + 0.5 * j, top + 0.35 + 0.5 * k)
                 for k in range(2) for i in range(3) for j in range(3)]
        for kind, residue, names, salt in (("water", "SOL", ("OW", "HW1", "HW2"), ("Na", "Na", "Cl")),
                                           ("water2", "HOH", ("O", "H", "H"), ("K", "Ca", "Mg", "Cs"))):
            ions = [(2 + i, s.upper(), s, spots[i]) for i, s in enumerate(salt)]
            water = [(10 + i, residue, n, (x + p, y + q, z)) for i, (x, y, z) in enumerate(spots[len(salt):])
                     for n, p, q in zip(names, (0.0, 0.0957, -0.024), (0.0, 0.0, 0.0927))]
            made["%s %s" % (part, kind)] = gro(clay + ions + water, box)
            made["%s %s first" % (part, kind)] = gro(ions + water + clay, box)
    for part in ("Kaolinite", "Pyrophyllite_Lee_Guggenheim_1981_GII_0.063_otho", "Gibbsite",
                 "Quartz", "Goethite", "Hectorite_F"):
        made[part + " edge"] = gro(*layer(part, [2, 2, 1], wider=1.0))
        atoms, box = layer(part, [2, 2, 1])
        dice = random.Random(part)
        made[part + " shaken"] = gro(
            [a[:3] + (tuple(v + dice.gauss(0, 0.012) for v in a[3]),)
             for a in atoms if dice.random() > 0.05], box)
    return made


def cases():
    """[(name, command, structure name or path, options)]"""
    c = []
    for p in sorted(glob.glob(os.path.join(CELLS, "*.pdb"))):
        n = os.path.basename(p)[:-4]
        c.append((n, "build", p, []))
        c.append((n + " clayff", "build", p, ["--forcefield", "clayff", "--replicate", "2", "1", "1"]))
    c.append(("Kaolinite 4x3x3", "build", cell("Kaolinite"), ["--replicate", "4", "3", "3"]))
    c.append(("Kaolinite gap", "build", cell("Kaolinite"), ["--replicate", "2", "2", "1", "--add-gap"]))
    for part, old, new in (("Pyrophyllite_Lee_Guggenheim_1981_GII_0.071", "Al", "Mgo"),
                           ("Pyrophyllite_trans", "Si", "Alt"), ("Hectorite_F", "Mg", "Li")):
        for seed in ("1", "7"):
            c.append(("%s %s to %s, seed %s" % (part, old, new, seed), "build", cell(part),
                      ["--replicate", "4", "3", "1", "--substitute", old, new, "4", "--seed", seed]))
    for m, part in (("Kaolinite", "Kaolinite"), ("Pyrophyllite", "Pyrophyllite_trans"), ("Talc", "Talc")):
        c.append((m + " tminff", "build", cell(part), ["--variant", "tminff", "--mineral", m]))
    for name in sorted(TEXTS):
        for command, options in (("system", ["--water", "opc"]), ("build", []),
                                 ("build", ["--forcefield", "clayff"])):
            if command == "build" or "water" in name:
                c.append((" ".join([name, command] + options), command, name, options))
    try:
        import gemmi      # noqa: F401
    except ImportError:
        print("note  no gemmi: .cif is not read")
        return c
    for n in ("nacl.cif", "quartz_esd.cif", "srtio3.cif"):
        c.append((n, "build", os.path.join(CIFS, n), ["--replicate", "2", "2", "2"]))
    return c


# ------------------------------------------------------------- comparison

def result(functions, command, structure, options):
    """{file: text} of one run on `functions`, or the message of a refusal."""
    mt.mff = functions
    with tempfile.TemporaryDirectory() as tmp:
        if structure in TEXTS:
            with open(os.path.join(tmp, "in.gro"), "w") as f:
                f.write(TEXTS[structure])
            structure = os.path.join(tmp, "in.gro")
        out, said = os.path.join(tmp, "out"), io.StringIO()
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(said):
            code = mt.main([command, structure, "-o", out] + options)
        if code:
            return {"message": said.getvalue().strip().split("\n")[-1].replace(tmp, "")}
        got = {}
        for name in ("min.itp", "conf.gro", "topol.top", "minff.json"):
            with open(os.path.join(out, name), encoding="utf-8") as f:
                text = f.read().replace(tmp, "")
            got[name] = re.sub(r"Generated by.*", "", text)
        # the lists of restraints follow from the types, which are compared
        got["min.itp"] = got["min.itp"].split("#ifdef POSRES")[0]
        return got


def differs(want, got):
    """What the first difference is, or None."""
    if want.keys() != got.keys():
        return "%s / %s" % (want.get("message", "files"), got.get("message", "files"))
    for name in want:
        a, b, section = want[name].split("\n"), got[name].split("\n"), ""
        if len(a) != len(b):
            return "%s: %d and %d lines" % (name, len(a), len(b))
        for n, (p, q) in enumerate(zip(a, b), 1):
            if p.startswith("["):
                section = p.strip("[] ")
            if p == q:
                continue
            u, v = p.split(), q.split()
            near = len(u) == len(v) and len(p) == len(q)
            for i, (s, t) in enumerate(zip(u, v)):
                if s == t or not near:
                    continue
                if name == "min.itp" and section == "angles" and i == 4:
                    near = abs(float(s) - float(t)) < (0.031 if float(s) > 179 else 0.011)
                elif name == "min.itp" and section == "bonds" and i == 4:
                    near = abs(float(s) - float(t)) < 0.00011      # nm, in a comment
                elif name == "conf.gro":
                    near = s.lstrip("-") == t.lstrip("-") == "0.000"
                else:
                    near = False
            if not near:
                return "%s line %d: %s | %s" % (name, n, p.strip()[:80], q.strip()[:80])
    return None


# Here atom 1 (an ion) has no bond, and atomipy then numbers bonds and angles one
# too low and takes the names of the wrong atoms: ECCE's differ on purpose.
ONE_OFF = {" ".join((part, water, "first build") + clay)
           for part in ("Kaolinite", "Pyrophyllite_trans", "Muscovite", "Brucite")
           for water in ("water", "water2") for clay in ((), ("--forcefield clayff",))
           } - {"Brucite water first build --forcefield clayff"}      # refused


def section(text, name):
    part = ("\n" + text).split("\n[ %s ]\n" % name)
    return [l.split(";")[0].split() for l in part[1].split("\n[")[0].split("\n")
            if l.split(";")[0].strip()] if len(part) > 1 else []


def differs_one_off(want, got, clay):
    """What differs besides atomipy's numbers being one too low, or None."""
    if differs(want, got) is None:
        return "no difference, but one is expected"
    itp = want["min.itp"], got["min.itp"]
    rest = [{k: v for k, v in files.items() if k != "min.itp"} for files in (want, got)]
    # the wrong pairs also gave a false warning of a layer bonded to its image
    for files in rest:
        summary = json.loads(files["minff.json"])
        summary["warnings"] = [w for w in summary["warnings"] if "own periodic image" not in w]
        files["minff.json"] = json.dumps(summary, indent=2)
    if differs(*rest):
        return differs(*rest)
    a, b = (section(t, "atoms") for t in itp)
    if a != b or not a:
        return "types or charges"
    if clay:      # its lists are made from the neighbours: topology_test.py
        return None
    a, b = (section(t, "angles") for t in itp)
    if not a or [[int(v) + 1 for v in t[:3]] for t in a] != [[int(v) for v in t[:3]] for t in b]:
        return "angles"
    for t, u in zip(a, b):      # 500: not an angle with H, in either's names
        if t[5] == u[5] == "500.00" and abs(float(t[4]) - float(u[4])) > (0.031 if float(t[4]) > 179 else 0.011):
            return "angle %s, %s and %s degrees" % ("-".join(u[:3]), t[4], u[4])
    return None


# ------------------------------------------------------------------ runs

if "--stored" in sys.argv:
    with lzma.open(STORED, "rt", encoding="utf-8") as f:
        kept = json.load(f)
    TEXTS, reference = kept["structures"], kept["results"]
    todo = cases()
    check({c[0] for c in todo} | {c for c in reference if ".cif" in c} == set(reference),
          "every stored case is run")
else:
    try:
        import atomipy_backend
    except ImportError as e:
        print("SKIP: atomipy cannot run: %s" % e)
        sys.exit(77)
    TEXTS, reference = structures(), {}
    todo = cases()

for case in todo:
    if "--stored" not in sys.argv:
        reference[case[0]] = result(atomipy_backend, *case[1:])
    if "--make" not in sys.argv:
        got, off = result(ecce_minerals, *case[1:]), case[0] in ONE_OFF
        what = (differs_one_off(reference[case[0]], got, "clayff" in case[0]) if off
                else differs(reference[case[0]], got))
        check(what is None, case[0] + (" (atomipy one off)" if off else "") + (": " + what if what else ""))
check(ONE_OFF <= {c[0] for c in todo}, "every expected difference is a case")
if "--make" in sys.argv:
    data = json.dumps({"structures": TEXTS, "results": reference}, sort_keys=True).encode()
    with open(STORED, "wb") as f:
        f.write(lzma.compress(data, preset=9))
elif "--stored" in sys.argv:
    check("numpy" not in sys.modules and "atomipy" not in sys.modules, "numpy and atomipy were not loaded")
print("%d failed" % fails if fails else "PASS")
sys.exit(1 if fails else 0)
