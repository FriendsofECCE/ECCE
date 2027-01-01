#!/usr/bin/env python3
"""ECCE-SE through the real Launch, local data: every run type of the code.

Each calculation's deck is made by the real ai.eccese, the calculation is
created, launched on `localhost` with nothing registered (the ecce-se of the
build, as in a package), followed by the job monitor to "completed", and the
stored properties are compared with the output the program left.  The ends of
the search from two ends are optimised by ecce-se itself first, and the IRC
starts from the transition state the Launch run before it found.

    tests/launch/eccese_test.py [--build build-cmake] [--keep] [--only NAME]

Exit status 77 (CTest SKIP) in a build without ECCE_OFFER_SE.
"""
import argparse
import math
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import onejob  # noqa: E402
from onejob import REPO, check, harness, numbers, same, say  # noqa: E402
# tests/apps has a dock_test.py too and onejob puts it first on the path.
import importlib.util  # noqa: E402
_spec = importlib.util.spec_from_file_location("launch_dock_test", os.path.join(HERE, "dock_test.py"))
_dock = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_dock)
CROWN = _dock.CROWN

PARSERS = os.path.join(REPO, "scripts", "parsers")
OUT = "eccese.seout"

WATER = [("O", [0, 0, 0]), ("H", [0.9, 0, 0.1]), ("H", [-0.2, 0.95, 0])]
BUTANE = [("C", [-1.9, .1, 0]), ("C", [-.6, -.7, 0]), ("C", [.6, .25, 0]), ("C", [1.9, -.55, 0]),
          ("H", [-2.77, -.56, 0]), ("H", [-1.95, .74, .88]), ("H", [-1.95, .74, -.88]), ("H", [-.57, -1.34, .88]),
          ("H", [-.57, -1.34, -.88]), ("H", [.57, .89, .88]), ("H", [.57, .89, -.88]), ("H", [2.77, .11, 0]),
          ("H", [1.95, -1.19, .88]), ("H", [1.95, -1.19, -.88])]
# 4-aminopyridine (the ring N takes the proton) and 2-hydroxypyridine (the
# pyridone form): the molecules of tests/xtb/protonation_test.py and tautomer_test.py.
AMINOPYRIDINE = [("N", [0, -1.39, 0]), ("C", [1.2037, -.695, 0]), ("C", [1.2037, .695, 0]), ("C", [0, 1.39, 0]),
                 ("C", [-1.2037, .695, 0]), ("C", [-1.2037, -.695, 0]), ("N", [0, 2.75, 0]),
                 ("H", [2.139, -1.235, 0]), ("H", [2.139, 1.235, 0]), ("H", [-2.139, 1.235, 0]),
                 ("H", [-2.139, -1.235, 0]), ("H", [.86, 3.28, 0]), ("H", [-.86, 3.28, 0])]
HYDROXYPYRIDINE = [("N", [0, -1.39, 0]), ("C", [1.2037, -.695, 0]), ("C", [1.2037, .695, 0]), ("C", [0, 1.39, 0]),
                   ("C", [-1.2037, .695, 0]), ("C", [-1.2037, -.695, 0]), ("O", [2.382, -1.375, 0]),
                   ("H", [2.85, -2.215, 0]), ("H", [2.139, 1.235, 0]), ("H", [0, 2.47, 0]),
                   ("H", [-2.139, 1.235, 0]), ("H", [-2.139, -1.235, 0])]
AMMONIA = [("N", [0, 0, .12]), ("H", [0, .94, -.28]), ("H", [.81, -.47, -.28]), ("H", [-.81, -.47, -.28])]
HCN_GUESS = [("C", [0, 0, 0]), ("N", [1.18, 0, 0]), ("H", [0.5, 1.1, 0])]
# Butadiene + ethene (tests/xtb/ts_test.py); the ethene at 4.2 and 1.62 A for the two ends.
DA = [("C", [-1.45, 0, 0]), ("C", [-0.70, 1.18, 0]), ("C", [0.70, 1.18, 0]), ("C", [1.45, 0, 0]),
      ("C", [-0.69, -0.5, 2.0]), ("C", [0.69, -0.5, 2.0]), ("H", [-2.37, -0.33, 0]), ("H", [-1.24, -1.04, 0]),
      ("H", [-1.24, 2.27, 0]), ("H", [1.24, 2.27, 0]), ("H", [1.24, -1.04, 0]), ("H", [2.37, -0.33, 0]),
      ("H", [-1.24, 0.43, 2.0]), ("H", [-1.24, -1.43, 2.0]), ("H", [1.24, 0.43, 2.0]), ("H", [1.24, -1.43, 2.0])]


# 18-crown-6 of tests/launch/dock_test.py with K+ last (the guest, atom 43), 2.5 A
# above the ring: far enough from every crown atom that ecce-docksplit sees two molecules.
CROWN_K = [(a, [x, y, z]) for a, x, y, z in CROWN] + [("K", [0.0, 0.0, 2.5])]


def da(height, lift=0.0):
    return [(a, [x, y + (lift if i == 4 or i == 5 else 0), height if z == 2.0 else z])
            for i, (a, (x, y, z)) in enumerate(DA)]


def frag(atoms):
    rows = ["x", "title:\tsetest", "type:\tmolecule", "charge:\t0", "num_atoms:\t%d" % len(atoms),
            "atom_info:\tsymbol cart", "atom_list:"]
    return "\n".join(rows + [" %s %.6f %.6f %.6f" % ((a,) + tuple(r)) for a, r in atoms]) + "\n"


def xyz(atoms, title="x"):
    return "%d\n%s\n" % (len(atoms), title) + "".join("%s %.6f %.6f %.6f\n" % ((a,) + tuple(r)) for a, r in atoms)


def deck(folder, atoms, runtype, settings="", product=None, charge=0):
    """The deck ai.eccese writes, or None and its messages."""
    os.makedirs(folder)
    with open(os.path.join(folder, "x.param"), "w") as h:
        h.write("title:\tsetest\nCategory:\tSE\nTheory:\tGFN2-xTB\nRunType:\t%s\nCharge:\t%d\n"
                "ES.ChemSys.Multiplicity:\t1\n%s" % (runtype, charge, settings))
    with open(os.path.join(folder, "x.frag"), "w") as h:
        h.write(frag(atoms))
    if product:
        #  The product the Calculation Editor writes for a search from two ends.
        with open(os.path.join(folder, "neb_product.xyz"), "w") as h:
            h.write(xyz(product, "product"))
    with open(os.path.join(PARSERS, "eccese.tpl")) as src, open(os.path.join(folder, "x.sein"), "w") as h:
        h.write(src.read())
    proc = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.eccese"), "-p", "-f", "-n", "x", "-t", "x.sein"],
                          cwd=folder, env=dict(os.environ, ECCE_HOME=REPO), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, universal_newlines=True)
    with open(os.path.join(folder, "x.sein")) as h:
        text = h.read()
    return (None if proc.returncode else text), proc.stdout


def printed(form, text):
    return [float(v) for v in re.findall(form, text, re.M)]


def lastAtoms(text, block="atoms"):
    """The symbols and positions of the last `begin <block>` of an output."""
    found = re.findall(r"^begin %s\b[^\n]*\n(.*?)^end %s" % (block, block), text, re.S | re.M)
    rows = [r.split() for r in found[-1].splitlines() if r.strip()] if found else []
    return [(r[1], [float(v) for v in r[3:6]]) for r in rows]


def stepAtoms(url):
    """Atoms per frame of the stored GEOMTRACE."""
    text = onejob.stored(url, "GEOMTRACE")
    steps = re.findall(r"<step [^>]*>(.*?)</step>", text, re.S)
    return [len(re.findall(r"[-+]?\d+\.\d+", s)) // 3 for s in steps]


def energyIsOutput(url, name, text):
    check(same(numbers(url, "TE"), printed(r"^energy_total\s+(\S+)", text)[-1:], 1e-6),
          name + ": the total energy is the last of the output", numbers(url, "TE"))


def imaginary(url):
    #  Below -50 cm-1: what is left of a translation or rotation may be slightly negative.
    return [f for f in numbers(url, "VIBFREQ") if f < -50]


# --- what each calculation must have stored ----------------------------------

def energy(s, url, name, text):
    onejob.haveProps(s, url, name, ["TE", "MULLIKEN", "DIPOLE", "ORBENG", "ORBOCC", "BONDORDER"])
    energyIsOutput(url, name, text)
    check(len(numbers(url, "MULLIKEN")) == 3, name + ": three atomic charges", numbers(url, "MULLIKEN"))


def geometry(s, url, name, text):
    onejob.haveProps(s, url, name, ["TE", "TEVEC", "GEOMTRACE", "EGRADVEC"])
    energyIsOutput(url, name, text)
    steps, energies = onejob.frames(url), numbers(url, "TEVEC")
    check(steps > 1 and len(energies) == steps, "%s: %d frames, each with its energy" % (name, steps), energies)
    check(energies and energies[-1] < energies[0], name + ": the energy went down", energies)


def vibration(s, url, name, text):
    onejob.haveProps(s, url, name, ["TE", "VIBFREQ", "VIBIR", "VIB", "EZEROPT", "ENTHALPY", "ENTROPY", "EGIBBS"])
    freq = numbers(url, "VIBFREQ")
    check(len(freq) == 9 and sum(1 for f in freq if f > 1000) == 3, name + ": 9 modes, 3 of them vibrations", freq)


def geovib(s, url, name, text):
    geometry(s, url, name, text)
    vibration(s, url, name, text)
    check(not imaginary(url), name + ": a minimum, no imaginary frequency", numbers(url, "VIBFREQ"))


def ensemble(atoms, least=2):
    """A conformer-search-like run: frames lowest first, each with its energy."""
    def look(s, url, name, text):
        onejob.haveProps(s, url, name, ["TE", "GEOMTRACE", "CONFREL", "MULLIKEN"])
        rel, sizes = numbers(url, "CONFREL"), stepAtoms(url)
        check(len(rel) >= least and rel[0] == 0 and rel == sorted(rel),
              "%s: at least %d structures, lowest first" % (name, least), rel)
        check(len(sizes) == len(rel) and set(sizes) == {atoms},
              "%s: one frame of %d atoms per structure" % (name, atoms), sizes)
        check(len(numbers(url, "MULLIKEN")) == atoms, name + ": charges of the lowest structure", numbers(url, "MULLIKEN"))
    return look


def stepCoords(url):
    """The positions of every atom, frame by frame, of the stored GEOMTRACE."""
    text = onejob.stored(url, "GEOMTRACE")
    frames = []
    for step in re.findall(r"<step [^>]*>(.*?)</step>", text, re.S):
        v = [float(x) for x in re.findall(r"[-+]?\d+\.\d+", step)]
        frames.append([v[i:i + 3] for i in range(0, len(v) - 2, 3)])
    return frames


def hostGuest(s, url, name, text):
    atoms = len(CROWN_K)
    ensemble(atoms, least=1)(s, url, name, text)
    onejob.haveProps(s, url, name, ["HGEINT", "HGDEPTH"])
    block = re.search(r"^begin host_guest[^\n]*\n(.*?)^end host_guest", text, re.S | re.M)
    parts = {r.split()[0]: r.split()[1:3] for r in block.group(1).splitlines() if r.strip()} if block else {}
    check(parts.get("host") == ["1-42", "0"] and parts.get("guest") == ["43", "1"],
          name + ": the crown is the host and K+ (atom 43, charge 1) the guest", parts)
    #  Both parts in every frame: all 43 atoms, and the K+ still next to an oxygen of the crown.
    oxygens = [i for i, (a, _) in enumerate(CROWN_K) if a == "O"]
    near = [min(math.dist(f[-1], f[i]) for i in oxygens) if len(f) == atoms else 99 for f in stepCoords(url)]
    check(near and max(near) < 3.5, name + ": K+ within 3.5 A of a crown oxygen in every frame", near)
    eint, depth, rel = numbers(url, "HGEINT"), numbers(url, "HGDEPTH"), numbers(url, "CONFREL")
    check(len(eint) == len(rel) and len(depth) == len(rel), name + ": E int and depth for every structure",
          (eint, depth, rel))
    check(eint and eint[0] < -20, name + ": K+ is bound strongly in the lowest structure", eint)
    check(depth and depth[0] > 0, name + ": K+ sits inside the crown in the lowest structure", depth)


def protonation(s, url, name, text):
    ensemble(len(AMINOPYRIDINE) + 1)(s, url, name, text)
    block = re.search(r"^begin protonation_sites[^\n]*\n(.*?)^end protonation_sites", text, re.S | re.M)
    sites = [int(r.split()[1]) for r in block.group(1).splitlines() if r.strip()] if block else []
    say("  sites %s at %s kcal/mol" % (sites, numbers(url, "CONFREL")))
    check(sites[:1] == [1] and 7 in sites[1:], name + ": ring N lowest, amine N higher", sites)


def shell(s, url, name, text):
    onejob.haveProps(s, url, name, ["TE", "GEOMTRACE", "MULLIKEN"])
    energyIsOutput(url, name, text)
    atoms = len(AMMONIA) + 3 * 3
    check(stepAtoms(url)[-1:] == [atoms], "%s: the last frame is the cluster of %d atoms" % (name, atoms), stepAtoms(url))
    check(len(numbers(url, "MULLIKEN")) == atoms, name + ": a charge for each atom of the cluster",
          len(numbers(url, "MULLIKEN")))
    check("shell_mean_binding" in text, name + ": the output has the mean binding energy")


def saddle(s, url, name, text):
    onejob.haveProps(s, url, name, ["TE", "GEOMTRACE", "VIBFREQ", "VIB"])
    check(len(imaginary(url)) == 1, name + ": exactly one imaginary frequency", numbers(url, "VIBFREQ"))


def twoEnds(s, url, name, text):
    saddle(s, url, name, text)
    ts = lastAtoms(text)
    d = math.dist(ts[0][1], ts[4][1]) if len(ts) == len(DA) else 0
    check(2.2 < d < 2.45, name + ": the forming C-C bond at %.3f A" % d)
    check("ts_path" in text, name + ": the output has the path")


def irc(s, url, name, text):
    onejob.haveProps(s, url, name, ["IRCCOORD", "IRCENERGY", "IRCGEOM"])
    points = numbers(url, "IRCCOORD")
    check(len(points) > 10 and len(numbers(url, "IRCENERGY")) == len(points),
          name + ": %d points on the path, each with its energy" % len(points), numbers(url, "IRCENERGY"))
    energies = numbers(url, "IRCENERGY")
    top = max(range(len(energies)), key=lambda i: energies[i]) if energies else -1
    check(0 < top < len(energies) - 1, name + ": the highest point lies inside the path", energies)


def ends(work):
    """Reactant and product of the Diels-Alder reaction, optimised by ecce-se."""
    made = []
    os.makedirs(work, exist_ok=True)
    for name, atoms in (("reactant", da(4.2)), ("product", da(1.62, 0.2))):
        inp = os.path.join(work, name + ".sein")
        with open(inp, "w") as h:
            h.write("runtype optimize\ncharge 0\nmultiplicity 1\ngeometry\n" +
                    "".join("%s %.6f %.6f %.6f\n" % ((a,) + tuple(r)) for a, r in atoms) + "end\n")
        done = subprocess.run([EXE, inp], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              universal_newlines=True)
        got = lastAtoms(done.stdout)
        if not check(done.returncode == 0 and len(got) == len(DA), "ecce-se optimised the " + name, done.stdout[-300:]):
            return None
        made.append(got)
    return made


def main():
    global EXE
    if not onejob.offered(args.build, "ECCE_OFFER_SE"):
        harness.skip("this build does not offer ECCE-SE (cmake -DECCE_OFFER_SE=ON)")
    harness.prerequisites(args.build, ())
    #  ai.eccese splits a host-and-guest structure with ecce-docksplit.
    os.environ.setdefault("ECCE_DOCKSPLIT", os.path.join(args.build, "ecce-docksplit"))
    packs = [d for d in os.environ.get("ECCE_PACK_DIRS", "").split(os.pathsep) if d]
    if not check(any(os.path.isdir(os.path.join(d, "ECCE-SE")) for d in packs), "the ECCE-SE pack is in ECCE_PACK_DIRS",
                 packs):
        return onejob.finish()
    EXE = harness.buildtree.exe(os.path.join(args.build, "src", "xtb", "ecce-se"))
    s = onejob.bundled(args.build, "eccese", "src/xtb/ecce-se", {}, args.keep)
    ts = {"ES.Runtype.GeomOpt.SearchFor": "Transition State"}
    #  name -> structure, run type, settings, what to check.
    jobs = [
        ("water-energy", WATER, "Energy", {}, energy),
        ("water-geometry", WATER, "Geometry", {}, geometry),
        ("water-vibration", WATER, "Vibration", {}, vibration),
        ("water-geovib", WATER, "GeoVib", {}, geovib),
        ("butane-conformers", BUTANE, "Conformer Search", {"ES.Runtype.ECCESE.ConformerStarts": 40},
         ensemble(len(BUTANE))),
        #  The amine N lies above the default window of 120 kJ/mol: 400 keeps it, as in eccese_protonation.
        ("aminopyridine-protonation", AMINOPYRIDINE, "Protonation Sites",
         {"ES.Runtype.ECCESE.ProtonationWindow": 400}, protonation),
        #  Host and Guest: the guest is the smallest molecule, the K+.
        ("crown-k-host-guest", CROWN_K, "Conformer Search",
         {"Charge": 1, "ES.Runtype.ECCESE.ConformerStarts": 4, "ES.Runtype.HostGuest.Analyse": 1,
          "ES.Runtype.Docking.LigandAtoms": "", "ES.Runtype.Docking.LigandCharge": 1}, hostGuest),
        ("hydroxypyridine-tautomers", HYDROXYPYRIDINE, "Tautomers", {}, ensemble(len(HYDROXYPYRIDINE))),
        ("ammonia-shell", AMMONIA, "Solvation Shell",
         {"ES.Runtype.ECCESE.ShellSolvent": "Water", "ES.Runtype.ECCESE.ShellCount": 3}, shell),
        ("hcn-ts", HCN_GUESS, "Geometry", ts, saddle),
        ("hcn-irc", None, "IRC", {"ES.Runtype.IRC.MaximumStepsValue": 100}, irc),
        ("diels-alder-two-ends", None, "Transition State (Two Ends)", {}, twoEnds),
    ]
    try:
        if not check(s.services(True), "services came up"):
            return 1
        rc, out = s.driver("machines", "ECCE-SE")
        check("localhost" in out.split(), "the Launcher offers localhost with nothing registered", out)
        work, rundir = onejob.folders(s)
        found = {}
        for name, atoms, runtype, settings, look in jobs:
            if args.only and name not in (args.only, "hcn-ts" if args.only == "hcn-irc" else None):
                continue
            say("--- " + name)
            product = None
            if runtype == "IRC":
                atoms = found.get("hcn-ts")
                if not check(atoms, name + ": the transition state of hcn-ts is there to start from"):
                    continue
            elif runtype == "Transition State (Two Ends)":
                pair = ends(os.path.join(work, "ends"))
                if not pair:
                    continue
                atoms, product = [(a, r) for (a, _), (_, r) in zip(DA, pair[0])], \
                    [(a, r) for (a, _), (_, r) in zip(DA, pair[1])]
            settings = dict(settings)
            charge = settings.pop("Charge", 0)
            text, said = deck(os.path.join(work, name), atoms, runtype,
                              "".join("%s:\t%s\n" % kv for kv in settings.items()), product, charge)
            if not check(text is not None, name + ": ai.eccese wrote the deck", said):
                continue
            url = onejob.run(s, name, (atoms, None), text, "eccese_es", "ECCE-SE", "eccese.sein", OUT,
                             "SE:GFN2-xTB", runtype, work, rundir)
            if url:
                output = onejob.output(url, OUT)
                look(s, url, name, output)
                if name == "hcn-ts":
                    found[name] = [(a, r) for (a, _), (_, r) in zip(HCN_GUESS, lastAtoms(output))]
    finally:
        s.stop()
    return onejob.finish()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--only", metavar="NAME", help="run just this calculation (hcn-irc runs hcn-ts first)")
    args = ap.parse_args()
    args.build = harness.buildtree.find(args.build)
    sys.exit(main())
