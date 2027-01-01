#!/usr/bin/env python3
"""ecce-gmxanalysis (#877, #822): GROMACS analysis tools on a stored GROMACS calculation.

Runs ECCE's mdanalysis on the calculation's traj.xtc and ecce_pp.top and ener.edr, or gmx on its
topol.tpr (in its Outputs folder), in a scratch directory and reports the .xvg data, as text, CSV or JSON.
Wx-free; the Builder's MD Analysis panel draws what this prints with --json.

  ecce-gmxanalysis <calc> groups                       molecule, residue, element and atom names
  ecce-gmxanalysis <calc> rdf --ref SEL --sel SEL      g(r) and coordination number cn(r)
  ecce-gmxanalysis <calc> energy [--terms A,B]         the terms of ener.edr; chosen ones vs time
  ecce-gmxanalysis <calc> rms --group SEL              RMSD from the starting structure
  ecce-gmxanalysis <calc> rmsf --group SEL [--per residue]
                                                       fluctuation about the average structure
  ecce-gmxanalysis <calc> gyrate --group SEL           radius of gyration
  ecce-gmxanalysis <calc> chains --group SEL           size of each chain (molecule) of the group:
                                                       Rg and end-to-end distance vs time
  ecce-gmxanalysis <calc> density --group SEL --axis z number or mass density along an axis
  ecce-gmxanalysis <calc> hbond --ref SEL [--sel SEL] [--distance NM] [--angle DEG]
                                                       hydrogen bonds vs time, their lifetime
                                                       and the donor-acceptor table
  ecce-gmxanalysis <calc> elastic     elastic constants of a crystal whose run strained the cell (LAMMPS)
  ecce-gmxanalysis <calc> heat [--plateau A,B]    thermal conductivity of a run set up for it (LAMMPS)
  ecce-gmxanalysis <calc> viscosity [--plateau A,B]    shear viscosity of a liquid from the
                                                       fluctuations of the pressure tensor

A selection SEL is one or more terms joined by "&" (all must hold), each
kind:name[,name...] with kind molecule, residue, element or atom (atom name),
or "protein" or "all".  Examples: "residue:NA", "residue:SOL & element:O", "element:Na,K".
The atoms are those of ecce_pp.top; without it gmx lists them from topol.tpr.

The energies and the pressure tensor are read from ener.edr by mdanalysis.

gmx is needed only for the atoms of topol.tpr, and for rdf and density
with --surf or --dens charge, in a box that is not periodic in all directions, and where
mdanalysis cannot read the run (a note says so). Without gmx, "groups" lists what cannot
be done and why (JSON needs_gmx). g(r) counts the atoms of the same molecule too, as gmx rdf does by default.

gmx is --gmx, else $ECCE_GROMACS, else gmx or gmx_mpi on PATH.

An ECCE-MD calculation has groups, rdf, energy and density, computed by ECCE
itself without gmx, from all frames of its eccemd.gro. The groups are those of the
atoms it moved: a hydrogen that belongs to a CH3 or CH4 site is not among them.
All three codes have chains, from the same program.
A LAMMPS run (code pack) has groups, rdf and density in the same way, from
lammps.lammpstrj; "atom" is the atom type of its force field (atom:Ob). A run in
reduced units, of either code, stays in them; its energies are per bead.

Code packs add analyses of GROMACS runs (parsers/<name>.mdanalysis); "groups" lists
under "offers" those that fit the run. They need no gmx if the run stored ecce_pp.top.
The Martini pack brings membrane: area per lipid and thickness of a membrane across z,
coarse-grained or all-atom. All frames are in the curves; the averages start at --begin,
without it after a third of the run.
"""
import argparse
import csv
import io
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ANALYSES = ("groups", "rdf", "energy", "rms", "rmsf", "gyrate", "density", "hbond", "residence", "conductivity",
            "viscosity", "elastic", "heat", "chains")

# Standard atomic masses, for atoms whose force field leaves the atomic number out.
MASSES = [
    ("H", 1.008), ("He", 4.0026), ("Li", 6.94), ("Be", 9.0122), ("B", 10.81),
    ("C", 12.011), ("N", 14.007), ("O", 15.999), ("F", 18.998), ("Ne", 20.180),
    ("Na", 22.990), ("Mg", 24.305), ("Al", 26.982), ("Si", 28.085), ("P", 30.974),
    ("S", 32.06), ("Cl", 35.45), ("Ar", 39.948), ("K", 39.098), ("Ca", 40.078),
    ("Ti", 47.867), ("Cr", 51.996), ("Mn", 54.938), ("Fe", 55.845), ("Co", 58.933),
    ("Ni", 58.693), ("Cu", 63.546), ("Zn", 65.38), ("Br", 79.904), ("Kr", 83.798),
    ("Rb", 85.468), ("Sr", 87.62), ("Ag", 107.87), ("Cd", 112.41), ("I", 126.90),
    ("Xe", 131.29), ("Cs", 132.91), ("Ba", 137.33), ("Au", 196.97), ("Hg", 200.59),
    ("Pb", 207.2),
]
SYMBOLS = ["X", "H", "He", "Li", "Be", "B", "C", "N", "O", "F", "Ne", "Na", "Mg",
           "Al", "Si", "P", "S", "Cl", "Ar", "K", "Ca", "Sc", "Ti", "V", "Cr", "Mn",
           "Fe", "Co", "Ni", "Cu", "Zn", "Ga", "Ge", "As", "Se", "Br", "Kr", "Rb",
           "Sr", "Y", "Zr", "Nb", "Mo", "Tc", "Ru", "Rh", "Pd", "Ag", "Cd", "In",
           "Sn", "Sb", "Te", "I", "Xe", "Cs", "Ba", "La", "Ce", "Pr", "Nd", "Pm",
           "Sm", "Eu", "Gd", "Tb", "Dy", "Ho", "Er", "Tm", "Yb", "Lu", "Hf", "Ta",
           "W", "Re", "Os", "Ir", "Pt", "Au", "Hg", "Tl", "Pb", "Bi"]
SUPERSCRIPT = str.maketrans("0123456789-+", "⁰¹²³⁴⁵⁶⁷⁸⁹⁻⁺")


class Failure(Exception):
    """A message for the user; the command exits 2 with it."""


# --- units --------------------------------------------------------------------

def pretty_unit(u):
    """gmx's "kg/m^3", "nm^-3", "bar nm" ... with real superscripts:
    kg m⁻³, nm⁻³.  A "/x^n" becomes " x⁻ⁿ"; kJ/mol stays as it is."""
    u = (u or "").strip().strip("()").strip()
    if u in ("", "-"):
        return ""
    u = re.sub(r"/([A-Za-z]+)\^(\d+)", lambda m: " %s^-%s" % (m.group(1), m.group(2)), u)
    return re.sub(r"\^(-?\d+)", lambda m: m.group(1).translate(SUPERSCRIPT), u)


# --- the calculation's files --------------------------------------------------

def calc_dir(arg):
    p = arg[len("file://"):] if arg.startswith("file://") else arg
    p = os.path.abspath(p.rstrip("/") or "/")
    if not os.path.isdir(p):
        raise Failure("%s is not a calculation folder" % arg)
    return p


def find_file(calc, name):
    for d in (os.path.join(calc, "Outputs"), calc):
        p = os.path.join(d, name)
        if os.path.isfile(p) and os.path.getsize(p) > 0:
            return p
    return None


def _small_texts(calc):
    """The calculation's small text files (job outputs, model XML) to look in."""
    for d in (os.path.join(calc, "Outputs"), calc):
        if not os.path.isdir(d):
            continue
        for n in sorted(os.listdir(d)):
            p = os.path.join(d, n)
            if os.path.isfile(p) and os.path.getsize(p) < 20 * 1024 * 1024:
                try:
                    yield n, open(p, errors="replace").read()
                except OSError:
                    pass


def why_missing(calc, name):
    """A precise reason why <name> is not stored with the calculation."""
    left = re.compile(r"%s was left in the run directory: it is larger than the "
                      r"(\d+) MB fetch limit" % re.escape(name))
    for _, text in _small_texts(calc):
        m = left.search(text)
        if m:
            return ("%s is not stored with this calculation: it was left in the "
                    "run directory on the compute host because it is larger than "
                    "the %s MB fetch limit (ECCE_GROMACS_FETCH_LIMIT). Fetch it "
                    "with ecce-fetch, or raise the limit and run again." % (name, m.group(1)))
    for _, text in _small_texts(calc):
        if re.search(r"<GmxLeaveTraj>\s*1\s*</GmxLeaveTraj>", text):
            return ("%s is not stored with this calculation: the task was set to "
                    "leave trajectory files on the machine (GROMACS Run settings, "
                    "Leave trajectory files on the machine)." % name)
    if name == "traj.xtc" and find_file(calc, "ener.edr"):
        return ("traj.xtc is not stored with this calculation: the run wrote no "
                "compressed trajectory (nstxout-compressed = 0) or it was not "
                "brought back from the compute host.")
    return ("%s is not stored with this calculation: it was not brought back from "
            "the compute host (runs made before ECCE fetched GROMACS's binary "
            "outputs keep it in the run directory only)." % name)


def need(calc, *names):
    paths = {}
    for n in names:
        p = find_file(calc, n)
        if not p:
            raise Failure(why_missing(calc, n))
        paths[n] = p
    return paths


# --- gmx ----------------------------------------------------------------------

def find_gmx(given):
    for cand in (given, os.environ.get("ECCE_GROMACS")):
        if cand:
            p = shutil.which(cand) if os.sep not in cand else cand
            if p and os.access(p, os.X_OK):
                return p
            raise Failure("gmx not found at %s" % cand)
    for n in ("gmx", "gmx_mpi"):
        p = shutil.which(n)
        if p:
            return p
    raise Failure("GROMACS (gmx) is not installed on this computer, or not on "
                  "PATH; set ECCE_GROMACS to its path")


class Gmx(object):
    def __init__(self, exe, work, threads):
        self.given, self.exe = exe, None
        self.work = work
        self.commands = []
        self.program_notes = []
        self.env = dict(os.environ, GMX_MAXBACKUP="-1", GMX_NO_QUOTES="1")
        self.env.setdefault("OMP_NUM_THREADS", str(threads))

    def run(self, args, stdin="", check=True):
        if not self.exe:                    # only now: most analyses never get here
            self.exe = find_gmx(self.given)
        argv = [self.exe] + args
        self.commands.append(argv + (["<<< %r" % stdin] if stdin else []))
        r = subprocess.run(argv, input=stdin.encode(), cwd=self.work, env=self.env,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        out = r.stdout.decode("utf-8", "replace")
        err = r.stderr.decode("utf-8", "replace")
        if r.returncode != 0 and check:
            # A crash leaves no message, only the last progress line.
            how = "crashed (signal %d) after" % -r.returncode if r.returncode < 0 else "failed"
            raise Failure("gmx %s %s: %s" % (args[0], how, gmx_error(err + out)))
        return out, err


def gmx_error(text):
    """The message between gmx's dashed lines ("Fatal error", "Error in user
    input", "File input/output error", ...), or the last lines."""
    m = re.search(r"^-{20,}\nProgram:.*?\n\n([A-Z][^\n]*:\n.*?)\n(?:\n|-{20,})", text, re.S | re.M)
    if m:
        return " ".join(m.group(1).split())
    lines = [" ".join(l.split()) for l in text.splitlines()
             if l.strip() and not l.startswith("---")]
    return " / ".join(lines[-3:]) or "no message"


def read_xvg(path):
    """-> (columns, legends, xlabel, ylabel): columns[0] is x."""
    cols, legends, xl, yl = [], {}, "", ""
    for line in open(path, errors="replace"):
        if line.startswith("@"):
            m = re.match(r'@\s+s(\d+)\s+legend\s+"(.*)"', line)
            if m:
                legends[int(m.group(1))] = m.group(2)
            m = re.match(r'@\s+([xy])axis\s+label\s+"(.*)"', line)
            if m:
                if m.group(1) == "x":
                    xl = m.group(2)
                else:
                    yl = m.group(2)
            continue
        if line.startswith("#") or not line.strip():
            continue
        vals = [float(v) for v in line.split()]
        while len(cols) < len(vals):
            cols.append([])
        for i, v in enumerate(vals):
            cols[i].append(v)
    return cols, legends, xl, yl


# --- topology and index groups ------------------------------------------------

def element_of(atomnumber, mass):
    if 0 < atomnumber < len(SYMBOLS):
        return SYMBOLS[atomnumber]
    if mass <= 0.5:
        return "X"       # virtual site or shell
    best = min(MASSES, key=lambda e: abs(e[1] - mass))
    return best[0] if abs(best[1] - mass) < 1.0 else "X"


# The interactions of a tpr that join bonded atoms; SETTLE is a rigid water.
BONDED = ("BONDS", "G96BONDS", "MORSE", "CUBICBONDS", "CONNBONDS", "HARMONIC", "FENEBONDS",
          "TABBONDS", "TABBONDSNC", "CONSTR", "CONSTRNC", "SETTLE")


def read_topology(gmx, tpr, extra=None):
    """Per atom in run order: (molecule type, residue name, atom name, element,
    mass, index in the molecule, residue index in the molecule, residue number,
    residues in the molecule).

    A dict given as extra gets "bonds", pairs of atom indices over the run, and
    "pbc", the run's periodic boundary conditions."""
    out, _ = gmx.run(["dump", "-s", tpr])
    blocks, types = [], {}
    cur = None
    section = None
    pbc = "xyz"
    for line in out.splitlines():
        s = line.strip()
        if cur is None and s.startswith("pbc "):
            pbc = s.split()[-1]
            continue
        m = re.match(r"moltype\s+=\s+(\d+)\s+\"(.*)\"", s)
        if m:
            blocks.append([int(m.group(1)), 0])
            continue
        m = re.match(r"#molecules\s+=\s+(\d+)", s)
        if m and blocks:
            blocks[-1][1] = int(m.group(1))
            continue
        m = re.match(r"moltype \((\d+)\):", s)
        if m:
            cur = {"name": "", "atoms": [], "names": [], "res": [], "nr": [],
                   "bonds": set()}
            types[int(m.group(1))] = cur
            section = None
            continue
        if cur is None:
            continue
        m = re.match(r'name="(.*)"$', s)
        if m and not cur["name"]:
            cur["name"] = m.group(1)
            continue
        m = re.match(r"atom\[\s*\d+\]=\{type=.*?m=\s*([-\d.eE+]+),\s*q=\s*([-\d.eE+]+).*resind=\s*(\d+),\s*atomnumber=\s*(-?\d+)", s)
        if m:
            cur["atoms"].append((float(m.group(1)), int(m.group(3)), int(m.group(4)), float(m.group(2))))
            continue
        m = re.match(r'atom\[\s*\d+\]=\{name="(.*)"\}', s)
        if m:
            cur["names"].append(m.group(1))
            continue
        m = re.match(r'residue\[\s*\d+\]=\{name="(.*?)"(?:,\s*nr=\s*(-?\d+))?', s)
        if m:
            cur["res"].append(m.group(1))
            cur["nr"].append(int(m.group(2) or len(cur["res"])))
            continue
        m = re.match(r"\d+ type=\d+ \((\w+)\)\s+(\d+)\s+(\d+)(?:\s+(\d+))?", s)
        if m:
            if m.group(1) in BONDED:
                i, j = int(m.group(2)), int(m.group(3))
                cur["bonds"].add((i, j))
                if m.group(1) == "SETTLE" and m.group(4):
                    cur["bonds"].add((i, int(m.group(4))))
            continue
        if s.startswith("grp[") or re.match(r"^x \(\d+x3\):", s):
            cur = None
    atoms, bonds = [], []
    for t, n in blocks:
        mt = types.get(t)
        if mt is None:
            raise Failure("cannot read molecule type %d from topol.tpr" % t)
        one = []
        for i, (mass, resind, z, _) in enumerate(mt["atoms"]):
            res = mt["res"][resind] if resind < len(mt["res"]) else ""
            name = mt["names"][i] if i < len(mt["names"]) else ""
            nr = mt["nr"][resind] if resind < len(mt["nr"]) else resind + 1
            one.append((mt["name"], res, name, element_of(z, mass), mass, i, resind, nr,
                        len(mt["res"])))
        if extra is not None:
            extra.setdefault("charges", []).extend([q for _, _, _, q in mt["atoms"]] * n)
            mols = extra.setdefault("molecule", [])
            first = mols[-1] + 1 if mols else 0
            for k in range(n):
                mols.extend([first + k] * len(one))
            for k in range(n):
                at = len(atoms) + k * len(one)
                bonds.extend((at + i, at + j) for i, j in sorted(mt["bonds"]))
        atoms.extend(one * n)
    if not atoms:
        raise Failure("topol.tpr lists no atoms (gmx dump gave no molecule types)")
    if extra is not None:
        extra.update(bonds=bonds, pbc=pbc)
    return atoms


def run_mdp(calc):
    """The text of the run's stored .mdp, empty without one."""
    for d in (os.path.join(calc, "Outputs"), os.path.join(calc, "Inputs"), calc):
        for n in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if n.endswith(".mdp"):
                with open(os.path.join(d, n), errors="replace") as h:
                    return h.read()
    return ""


def run_pbc(calc):
    """The pbc of the run; xyz, the default of GROMACS, where it is not said."""
    m = re.search(r"^\s*pbc\s*=\s*(\w+)", run_mdp(calc), re.M | re.I)
    return m.group(1).lower() if m else "xyz"


def pull_groups(calc, atoms):
    """The atoms (from 0) of the two groups a pull or an umbrella holds apart,
    [] when the run has none.  Groups as gromacs.mkndx makes them."""
    mdp = run_mdp(calc)
    says = dict((k.lower().replace("_", "-"), v) for k, v in
                re.findall(r"^[ \t]*(pull[\w-]*)[ \t]*=[ \t]*([^;\n]*?)[ \t]*(?:;.*)?$", mdp, re.M | re.I))
    pair = says.get("pull-coord1-groups", "").split()
    if says.get("pull", "no").lower() != "yes" or len(pair) != 2:
        return []
    made = dict((n.lower(), d.split()) for n, d in
                re.findall(r"^;[ \t]*ecce-group[ \t]+(\S+)[ \t]*=[ \t]*(.+?)[ \t]*$", mdp, re.M))
    out = []
    for g in pair:
        name = says.get("pull-group%s-name" % g, "")
        parts = made.get(name.lower(), [name])
        out.append([i for i, a in enumerate(atoms) if a[1] in parts or "mol:" + a[0] in parts])
    return out if out[0] and out[1] else []


# Bond functions that hold two atoms together, as BONDED: 10 is a restraint.
BOND_FUNCTIONS = ("1", "2", "3", "4", "5", "6", "7", "8", "9")


def read_pp(path, extra=None):
    """As read_topology, from ecce_pp.top: the topology grompp wrote for the run
    with every #include and #ifdef resolved.  No GROMACS is needed."""
    kinds, types, blocks = {}, {}, []
    section, cur, held = "", None, ""
    with open(path, encoding="utf-8", errors="replace") as h:
        for raw in h:
            line = held + raw.split(";", 1)[0].strip()
            held = ""
            if line.endswith("\\"):
                held = line[:-1] + " "
                continue
            if not line or line[0] == "#":
                continue
            if line[0] == "[":
                section = line.strip("[] \t").lower()
                if section in ("system", "molecules", "intermolecular_interactions"):
                    cur = None
                continue
            w = line.split()
            if section == "atomtypes":
                # name [bonded type] [atomic number] mass charge kind ...
                k = next((i for i in range(3, len(w)) if len(w[i]) == 1 and w[i] in "ASVD"
                          and _number(w[i - 1]) and _number(w[i - 2])), 0)
                if k:
                    z = int(w[k - 3]) if k > 3 and w[k - 3].isdigit() else -1
                    kinds[w[0]] = (float(w[k - 2]), float(w[k - 1]), z)
            elif section == "moleculetype":
                cur = types[w[0]] = {"atoms": [], "bonds": set(), "residues": 0}
                last = None
            elif section == "molecules" and len(w) > 1:
                blocks.append((w[0], int(w[1])))
            elif cur is None:
                continue
            elif section == "atoms" and len(w) >= 5:
                mass, q, z = kinds.get(w[1], (0.0, 0.0, -1))
                q = float(w[6]) if len(w) > 6 else q
                mass = float(w[7]) if len(w) > 7 else mass
                if w[2] != last:
                    cur["residues"] += 1
                    last = w[2]
                cur["atoms"].append((w[3], w[4], mass, q, z, cur["residues"] - 1,
                                     int(re.match(r"-?\d+", w[2]).group())))
            elif section in ("bonds", "constraints"):
                if section == "constraints" or len(w) < 3 or w[2] in BOND_FUNCTIONS:
                    cur["bonds"].add((int(w[0]) - 1, int(w[1]) - 1))
            elif section == "settles":
                i = int(w[0]) - 1
                cur["bonds"].update(((i, i + 1), (i, i + 2)))
            elif section.startswith(("virtual_sites", "dummies")):
                # A site has no bond; the first atom that places it stands in for one.
                cur["bonds"].add((int(w[0]) - 1, int(w[2 if section.endswith("n") else 1]) - 1))
    atoms, bonds, charges, molecule = [], [], [], []
    for name, n in blocks:
        if name not in types:                   # grompp too takes another case
            name = next((t for t in types if t.lower() == name.lower()), name)
        mt = types.get(name)
        if mt is None:
            raise Failure("%s does not describe the molecule %s" % (os.path.basename(path), name))
        one = [(name, r, at, element_of(z, mass), mass, i, ri, nr, mt["residues"])
               for i, (r, at, mass, _, z, ri, nr) in enumerate(mt["atoms"])]
        q = [at[3] for at in mt["atoms"]]
        pairs = sorted(mt["bonds"])
        for _ in range(n):
            if extra is not None:
                first = len(atoms)
                bonds.extend((first + i, first + j) for i, j in pairs)
                molecule.extend([molecule[-1] + 1 if molecule else 0] * len(one))
                charges.extend(q)
            atoms.extend(one)
    if not atoms:
        raise Failure("%s lists no atoms" % os.path.basename(path))
    if extra is not None:
        extra.update(bonds=bonds, charges=charges, molecule=molecule)
    return atoms


def _number(text):
    try:
        float(text)
        return True
    except ValueError:
        return False


def topology(calc, gmx, extra=None):
    """The atoms of the run: from the topology stored with it, else from
    topol.tpr, which only gmx can read."""
    pp = find_file(calc, "ecce_pp.top")
    if pp:
        atoms = read_pp(pp, extra)
        if extra is not None:
            extra["pbc"] = run_pbc(calc)
            extra["pull"] = pull_groups(calc, atoms)
        return atoms
    tpr = need(calc, "topol.tpr")["topol.tpr"]
    try:
        gmx.exe = gmx.exe or find_gmx(gmx.given)
    except Failure as e:
        raise Failure("The atoms of this run are listed only in topol.tpr (ecce_pp.top is not "
                      "stored with it), and that file can be read only with GROMACS. " + str(e))
    return read_topology(gmx, tpr, extra)


# The residues of a protein as GROMACS and its force fields name them.
PROTEIN = set("""
ALA ARG ARGN ARGP ASH ASN ASP ASPH ASPP CYS CYSH CYS1 CYS2 CYX CYM GLH GLN GLU GLUH GLUP GLY
HID HIE HIP HIS HISA HISB HISD HISE HISH HIS1 HIS2 HSD HSE HSP HYP ILE LEU LSN LYN LYS LYSH
MET MSE PHE PRO SER THR TRP TYR VAL ACE NAC NH2 NME NMA CT3 SEP TPO PTR ORN DAB
""".split())
PROTEIN |= set(end + r for r in list(PROTEIN) if len(r) == 3 for end in "NC")


def group_names(atoms):
    def count(k):
        seen = {}
        for a in atoms:
            seen[a[k]] = seen.get(a[k], 0) + 1
        return [{"name": n, "atoms": c} for n, c in seen.items()]
    return {"atoms": len(atoms), "molecules": count(0), "residues": count(1),
            "atomnames": count(2), "elements": count(3),
            "protein": sum(1 for a in atoms if a[1] in PROTEIN)}


KINDS = {"molecule": 0, "mol": 0, "residue": 1, "res": 1, "resname": 1,
         "atom": 2, "name": 2, "element": 3, "el": 3}


def select(atoms, spec):
    """1-based atom numbers of the selection; Failure for a bad or empty one."""
    spec = (spec or "").strip()
    if not spec:
        raise Failure("an empty selection")
    terms = [t.strip() for t in spec.split("&")]
    keep = None
    for term in terms:
        if term.lower() in ("all", "system"):
            hit = set(range(len(atoms)))
        elif term.lower() == "protein":
            hit = set(i for i, a in enumerate(atoms) if a[1] in PROTEIN)
        else:
            if ":" not in term:
                raise Failure("selection term '%s' is not kind:name (kinds: molecule, "
                              "residue, element, atom), protein or all" % term)
            kind, names = term.split(":", 1)
            k = KINDS.get(kind.strip().lower())
            if k is None:
                raise Failure("unknown selection kind '%s' (molecule, residue, element, "
                              "atom)" % kind.strip())
            want = set(n.strip() for n in names.split(",") if n.strip())
            if k == 3:
                want = set(n.capitalize() for n in want)
            hit = set(i for i, a in enumerate(atoms) if a[k] in want)
        keep = hit if keep is None else keep & hit
    if not keep:
        raise Failure("the selection '%s' has no atoms" % spec)
    return [i + 1 for i in sorted(keep)]


def write_index(path, groups):
    with open(path, "w") as h:
        for name, idx in groups:
            h.write("[ %s ]\n" % name)
            for k in range(0, len(idx), 15):
                h.write(" ".join(str(i) for i in idx[k:k + 15]) + "\n")


def make_groups(atoms, work, specs):
    """Index file with one group per selection: [(name, spec, natoms)]."""
    groups, made = [], []
    for k, spec in enumerate(specs):
        idx = select(atoms, spec)
        name = "ecce_sel%d" % (k + 1)
        groups.append((name, idx))
        made.append({"name": name, "selection": spec, "atoms": len(idx)})
    ndx = os.path.join(work, "ecce_groups.ndx")
    write_index(ndx, groups)
    return ndx, made


# --- analyses -----------------------------------------------------------------

def time_args(a):
    t = []
    if a.begin is not None:
        t += ["-b", "%g" % a.begin]
    if a.end is not None:
        t += ["-e", "%g" % a.end]
    return t


def smooth(g, half):
    out = []
    for i in range(len(g)):
        w = g[max(0, i - half):i + half + 1]
        out.append(sum(w) / len(w))
    return out


def first_peak_and_minimum(r, g, cn, unit="nm"):
    """First peak of g(r) and the first minimum after it, found on g smoothed
    over 0.01 nm (a short run's g(r) is noisy bin to bin): the peak is the
    maximum of the first stretch above 1, the minimum the lowest point before
    g, having fallen below 1, rises above 1 again.  cn is read at the minimum."""
    n = len(g)
    if n < 3:
        return []
    half = max(1, int(round(0.005 / max(r[1] - r[0], 1e-6))))
    s = smooth(g, half)
    i = next((k for k in range(n) if s[k] > 1.0), None)
    if i is None:
        return []
    j = i
    while j < n and s[j] > 1.0:
        j += 1
    peak = max(range(i, j), key=lambda k: s[k])
    out = [{"name": "first peak position", "value": r[peak], "unit": unit},
           {"name": "first peak height g(r)", "value": s[peak], "unit": ""}]
    if j >= n:
        return out
    k = j
    while k < n and s[k] <= 1.0:
        k += 1
    if k >= n:
        return out
    lo = min(range(peak, k), key=lambda m: s[m])
    out += [{"name": "first minimum position", "value": r[lo], "unit": unit},
            {"name": "coordination number (to the first minimum)",
             "value": cn[lo] if lo < len(cn) else float("nan"), "unit": ""}]
    return out


def shared(a, gmx, f, atoms, pbc, res, extra=None):
    """True if ECCE's own mdanalysis did the analysis, as for the other MD codes.

    What it cannot read is left to gmx, and a note says why."""
    why = "the box is not periodic in x, y and z" if pbc != "xyz" else ""
    if not why:
        for spec in ((a.ref, a.sel) if a.analysis in ("rdf", "residence", "conductivity") else (a.group,)):
            select(atoms, spec)          # a wrong selection is an error for both
        try:
            getattr(GromacsRun(gmx, f["traj.xtc"], atoms, extra), "do_" + a.analysis)(a, res)
            return True
        except Failure as e:
            why = str(e)
    res["notes"].append("Done by gmx %s, not by ECCE's own analysis: %s." % (a.analysis, why))
    return False


def do_rdf(a, calc, gmx, res):
    f = need(calc, "traj.xtc")
    if not a.ref or not a.sel:
        raise Failure("rdf needs --ref and --sel")
    extra = {}
    atoms = topology(calc, gmx, extra)
    if not a.surf and shared(a, gmx, f, atoms, extra["pbc"], res):
        return
    ndx, made = make_groups(atoms, gmx.work, [a.ref, a.sel])
    res["groups"] = made
    args = ["rdf", "-s", tpr_of(calc), "-f", f["traj.xtc"], "-n", ndx,
            "-ref", made[0]["name"], "-sel", made[1]["name"],
            "-bin", "%g" % a.bin, "-o", "rdf.xvg", "-cn", "cn.xvg"]
    if a.rmax > 0:
        args += ["-rmax", "%g" % a.rmax]
    if a.surf:
        args += ["-surf", a.surf]
    args += time_args(a)
    gmx.run(args)
    rdf, _, _, _ = read_xvg(os.path.join(gmx.work, "rdf.xvg"))
    cn, _, _, _ = read_xvg(os.path.join(gmx.work, "cn.xvg"))
    r, g = rdf[0], rdf[1]
    # gmx leaves r = 0 out of cn.xvg: without it cn(r) would be a bin off.
    c = cn[1] if len(cn) > 1 else []
    if c and cn[0][0] > r[0]:
        c = [0.0] + c
    res["x"] = {"name": "r", "unit": "nm", "values": r}
    res["series"] = [{"name": "g(r)", "unit": "", "values": g},
                     {"name": "cn(r)", "unit": "", "values": c}]
    res["summary"] = first_peak_and_minimum(r, g, c)
    res["notes"].append("g(r) of %s (%d atoms) around %s (%d atoms); cn(r) is the "
                        "number of %s atoms within r of one %s atom (gmx rdf -cn). The peak and "
                        "minimum are read from g(r) smoothed over 0.01 nm."
                        % (a.sel, made[1]["atoms"], a.ref, made[0]["atoms"], a.sel, a.ref))


def energy_terms(gmx, edr):
    """The names in the energy file, with dashes for blanks as gmx energy lists them."""
    return [" ".join(w[2:]).replace(" ", "-") for w in run_mdanalysis(gmx, ["--edr", edr])
            if w[0] == "term"]


def energy_columns(gmx, edr, names, picks, span=()):
    """(times, [values of each], [statistics of each]) of the terms, by their place in names."""
    rows = run_mdanalysis(gmx, ["--edr", edr, "--terms", ",".join(str(k + 1) for k in picks)] + list(span))
    data = [[float(v) for v in w[1:]] for w in rows if w[0] == "e"]
    cols = [list(c) for c in zip(*data)]
    stats = [dict(zip(("average", "error estimate", "rmsd", "drift"),
                      (None if v == "-" else float(v) for v in w[2:6])),
                  points=int(w[6]), exact=w[7] == "1", unit=pretty_unit(" ".join(w[8:])))
             for w in rows if w[0] == "average"]
    return cols[0], cols[1:], stats


def say_if_missing(a, calc, gmx):
    why = needs_gmx(calc, gmx.given)
    key = a.analysis + (":" + a.dens if a.analysis == "density" else "")
    if key in why or a.analysis in why:
        raise Failure(why.get(a.analysis) or why[key])


def do_energy(a, calc, gmx, res):
    edr = need(calc, "ener.edr")["ener.edr"]
    names = energy_terms(gmx, edr)
    res["terms"] = names
    if not a.terms:
        res["notes"].append("%d terms; choose some with --terms" % len(names))
        return
    lower = [n.lower() for n in names]
    picks = []
    for w in (t.strip() for t in a.terms.split(",")):
        if not w:
            continue
        if w.replace(" ", "-").lower() not in lower:
            raise Failure("ener.edr has no term '%s' (it has: %s)" % (w, ", ".join(names)))
        picks.append(lower.index(w.replace(" ", "-").lower()))
    if not picks:
        raise Failure("--terms names no term")
    times, cols, stats = energy_columns(gmx, edr, names, picks, window(a))
    res["x"] = {"name": "time", "unit": "ps", "values": times}
    res["series"] = [{"name": names[k], "unit": st["unit"], "values": c}
                     for k, c, st in zip(picks, cols, stats)]
    res["summary"] = [dict(((q, st[q]) for q in ("average", "error estimate", "rmsd", "drift")),
                           name=names[k], unit=st["unit"]) for k, st in zip(picks, stats)]
    points = max(st["points"] for st in stats)
    res["notes"].append("Averages, error estimates, RMSD and total drift over the run (the drift "
                        "is a least-squares line's change from start to end), defined as in gmx "
                        "energy, over %s."
                        % ("%d points: the run summed its energies between the stored ones too" % points
                           if all(st["exact"] for st in stats) else
                           "the %d stored points" % len(times)))


def tpr_of(calc):
    return need(calc, "topol.tpr")["topol.tpr"]


def selection_tool(a, calc, gmx, res, extra):
    described = isinstance(gmx, Described)
    f = None if described else need(calc, "traj.xtc")
    if not a.group and not a.ref:
        raise Failure("%s needs --group" % a.analysis)
    if described:
        return gmx.selection(a, res, extra)
    return f, topology(calc, gmx, extra)


def write_whole(gmx, atoms, extra, used):
    """whole.txt for mdanalysis: the atoms used (from 1), and all bonds of their molecules."""
    mol = extra["molecule"]
    touched = set(mol[i - 1] for i in used)
    with open(os.path.join(gmx.work, "whole.txt"), "w") as h:
        h.write("natoms %d\n" % len(atoms))
        for i in used:
            h.write("atom %d %d %.9g\n" % (i, mol[i - 1], atoms[i - 1][4]))
        for i, j in extra["bonds"]:
            if mol[i] in touched:
                h.write("bond %d %d\n" % (i + 1, j + 1))
        for g, members in enumerate(extra.get("pull") or []):
            for i in members:
                if mol[i] in touched:
                    h.write("pull %d %d %d %.9g\n" % (g + 1, i + 1, mol[i], atoms[i][4]))


def whole_frames(gmx, traj, out, first=False):
    # A described run (LAMMPS) gives the units of its trajectory; the .trr is in nm and ps.
    run_mdanalysis(gmx, ["--whole", "whole.txt", "--traj", traj, "--out", out]
                   + (["--first"] if first else []) + getattr(gmx, "system", []))


def start_from_tpr(gmx, tpr, ndx, dest):
    """The starting structure of a run that has no trajectory, whole, only the
    atoms of the group ecce_used."""
    # trjconv crashes on a .g96 (gmx 2025.2), and a .gro is rounded to 0.001 nm.
    gmx.run(["editconf", "-f", tpr, "-o", "start.g96"])
    gmx.run(["convert-trj", "-s", tpr, "-f", "start.g96", "-o", "cut.trr"])
    gmx.run(["trjconv", "-s", tpr, "-f", "cut.trr", "-n", ndx, "-pbc", "whole", "-o", dest],
            "ecce_used\n")


def write_atoms(gmx, atoms, used, infit, inout):
    where = places(atoms)
    with open(os.path.join(gmx.work, "atoms.txt"), "w") as h:
        for i in used:
            h.write("%d %d %.9g %d %d\n" % (where[i - 1][0], where[i - 1][1], atoms[i - 1][4],
                                            i in infit, i in inout))


def do_rms(a, calc, gmx, res):
    extra = {}
    f, atoms = selection_tool(a, calc, gmx, res, extra)
    fit = a.fit or a.group
    infit, inout = set(select(atoms, fit)), set(select(atoms, a.group))
    if len(infit) < 3:
        raise Failure("the fit needs at least three atoms; '%s' has %d" % (fit, len(infit)))
    used = sorted(infit | inout)
    res["groups"] = [{"name": "fit", "selection": fit, "atoms": len(infit)},
                     {"name": "group", "selection": a.group, "atoms": len(inout)}]
    write_atoms(gmx, atoms, used, infit, inout)
    write_whole(gmx, atoms, extra, used)
    whole_frames(gmx, f["traj.xtc"], "whole.trr")

    against = a.against
    more, label = [], "the starting structure"
    if against == "calc":
        if not a.refcalc:
            raise Failure("--against calc needs --refcalc, the other calculation's folder")
        other = calc_dir(a.refcalc)
        also = {}
        theirs = topology(other, gmx, also)
        same = len(theirs) == len(atoms) and all(
            theirs[i - 1][2] == atoms[i - 1][2] and abs(theirs[i - 1][4] - atoms[i - 1][4]) < 0.01
            for i in used)
        if not same:
            raise Failure("%s does not have the same atoms as this calculation (%d against %d "
                          "atoms, or other atom names or masses in the group)"
                          % (a.refcalc, len(theirs), len(atoms)))
        begins = find_file(other, "traj.xtc")
        if begins:
            write_whole(gmx, theirs, also, used)
            whole_frames(gmx, begins, "ref.trr", True)
        else:
            try:
                ndx = os.path.join(gmx.work, "ecce_groups.ndx")
                write_index(ndx, [("ecce_used", used)])
                start_from_tpr(gmx, tpr_of(other), ndx, "ref.trr")
            except Failure as e:
                raise Failure("%s has no trajectory to take its starting structure from. %s"
                              % (os.path.basename(other), e))
        label = "the starting structure of " + os.path.basename(other)
    else:
        # GROMACS writes the structure a run starts from as its first frame.
        whole_frames(gmx, f["traj.xtc"], "ref.trr", True)
        if against == "frame":
            if a.refframe is None:
                raise Failure("--against frame needs --refframe, its time in ps")
            more = ["--ref-frame", "%.10g" % a.refframe]
            label = "the frame at %g ps" % a.refframe
        elif against == "average":
            more = ["--ref-average"]
            label = "the average structure"
    rows = run_mdanalysis(gmx, ["--rmsd", "atoms.txt", "--ref", "ref.trr", "--traj", "whole.trr"]
                          + more + window(a))
    t = [float(w[1]) for w in rows if w[0] == "rmsd"]
    v = [float(w[2]) for w in rows if w[0] == "rmsd"]
    said = dict((w[0], w[1:]) for w in rows if w[0] != "rmsd")
    if against == "frame":
        label = "the frame at %.6g ps" % float(said["reference"][0])
    res["x"] = {"name": "time", "unit": "ps", "values": t}
    res["series"] = [{"name": "RMSD from %s" % label, "unit": "nm", "values": v}]
    res["summary"] = [{"name": "reference", "value": label, "unit": ""},
                      {"name": "mean RMSD", "value": sum(v) / len(v), "unit": "nm"},
                      {"name": "final RMSD", "value": v[-1], "unit": "nm"},
                      {"name": "maximum RMSD", "value": max(v), "unit": "nm"}]
    res["notes"].append("Mass-weighted RMSD of %s from %s over %d frames (%g to %g ps), after a "
                        "mass-weighted least-squares fit on %s; molecules were made whole and "
                        "followed across the periodic box."
                        % (a.group, label, len(t), t[0], t[-1], fit))
    if against == "average":
        res["notes"].append("The average is the mean of the frames fitted on the starting "
                            "structure; the RMSD of a frame is then measured after a fit on it.")


def find_mdanalysis():
    """ECCE's own trajectory program, beside this script in an installed ECCE."""
    given = os.environ.get("ECCE_MDANALYSIS")
    if given:
        if shutil.which(given):
            return shutil.which(given)
        raise Failure("mdanalysis not found at %s (ECCE_MDANALYSIS)" % given)
    exe = "mdanalysis.exe" if os.name == "nt" else "mdanalysis"
    dirs = [os.path.dirname(os.path.realpath(__file__))]
    if os.environ.get("ECCE_HOME"):
        dirs.insert(0, os.path.join(os.environ["ECCE_HOME"], "bin"))
    for d in dirs:
        if os.access(os.path.join(d, exe), os.X_OK):
            return os.path.join(d, exe)
    p = shutil.which("ecce-mdanalysis")
    if p:
        return p
    raise Failure("ECCE's mdanalysis program is not installed; set ECCE_MDANALYSIS "
                  "to its path")


def run_mdanalysis(gmx, args):
    """The lines mdanalysis prints, each split into words."""
    argv = [find_mdanalysis()] + args
    gmx.commands.append(argv)
    r = subprocess.run(argv, cwd=gmx.work, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if r.returncode != 0:
        why = r.stderr.decode("utf-8", "replace").strip().splitlines()
        raise Failure(why[-1].replace("mdanalysis: ", "") if why else "mdanalysis failed")
    lines = [l for l in r.stdout.decode("utf-8", "replace").splitlines() if l.strip()]
    # "note: ..." is for the user (a trajectory cut off in a frame), no result row.
    gmx.program_notes += [l[6:] for l in lines if l.startswith("note: ") and
                          l[6:] not in gmx.program_notes]
    return [l.split() for l in lines if not l.startswith("note: ")]


def window(a):
    """--begin and --end as mdanalysis takes them."""
    return ((["--from", "%.10g" % a.begin] if a.begin is not None else []) +
            (["--to", "%.10g" % a.end] if a.end is not None else []))


def places(atoms):
    """Per atom: (molecule index, residue index, residue number), over the run.

    Molecules of one residue are numbered on from the largest residue number of
    the others, as every gmx tool numbers them."""
    out = []
    mol, resid, last = -1, -1, None
    single = max([a[7] for a in atoms if a[8] > 1] or [0])
    for a in atoms:
        if a[5] == 0:
            mol += 1
            last = None
            single += a[8] <= 1
        if a[6] != last:
            resid += 1
            last = a[6]
        out.append((mol, resid, a[7] if a[8] > 1 else single))
    return out


def do_rmsf(a, calc, gmx, res):
    extra = {}
    f, atoms = selection_tool(a, calc, gmx, res, extra)
    if not a.group:
        raise Failure("rmsf needs --group")
    fit = a.fit or a.group
    infit, inout = set(select(atoms, fit)), set(select(atoms, a.group))
    if len(infit) < 3:
        raise Failure("the fit needs at least three atoms; '%s' has %d" % (fit, len(infit)))
    used = sorted(infit | inout)
    where = places(atoms)
    res["groups"] = [{"name": "fit", "selection": fit, "atoms": len(infit)},
                     {"name": "group", "selection": a.group, "atoms": len(inout)}]
    write_atoms(gmx, atoms, used, infit, inout)
    # A chain longer than half the box is right too, being whole along its bonds.
    # All frames: molecules are followed from the start.
    write_whole(gmx, atoms, extra, used)
    whole_frames(gmx, f["traj.xtc"], "whole.trr")
    whole_frames(gmx, f["traj.xtc"], "start.trr", True)
    got = {"atom": [], "residue": []}
    for w in run_mdanalysis(gmx, ["--rmsf", "atoms.txt", "--ref", "start.trr",
                                  "--traj", "whole.trr"] + window(a)):
        if w[0] in got:
            got[w[0]].append(float(w[1]))
        elif w[0] == "frames":
            frames, first, last = int(w[1]), float(w[2]), float(w[3])
        elif w[0] == "jumps":
            jumps = int(w[1])

    shown = sorted(inout)
    if a.per == "residue":
        firsts = [i for k, i in enumerate(shown)
                  if k == 0 or where[i - 1][1] != where[shown[k - 1] - 1][1]]
        x = [where[i - 1][2] for i in firsts]
        labels = ["%s %d" % (atoms[i - 1][1], where[i - 1][2]) for i in firsts]
        if any(q <= p for p, q in zip(x, x[1:])):
            # Chains that each start at 1 would be drawn over one another.
            x = [where[i - 1][1] + 1 for i in firsts]
            res["notes"].append("Residue numbers repeat in this group (several chains): the "
                                "axis counts the residues of the run from 1; the exported "
                                "table names each one.")
        v = got["residue"]
        of = dict(zip([where[i - 1][1] for i in firsts], v))
        per_atom = [of[where[i - 1][1]] for i in shown]
    else:
        x = shown
        labels = ["%s %d %s" % (atoms[i - 1][1], where[i - 1][2], atoms[i - 1][2])
                  for i in shown]
        v = per_atom = got["atom"]
    if len(v) != len(x) or len(per_atom) != len(shown):
        raise Failure("mdanalysis gave %d values for %d %ss" % (len(v), len(x), a.per))
    res["x"] = {"name": "%s number" % a.per, "unit": "", "values": x,
                "label name": a.per, "labels": labels}
    res["series"] = [{"name": "RMSF", "unit": "nm", "values": v}]
    # For colouring the structure: a value for each atom, also per residue.
    res["atoms"] = {"total": len(atoms), "numbers": shown, "values": per_atom}
    top = v.index(max(v))
    res["summary"] = [{"name": "mean RMSF", "value": sum(v) / len(v), "unit": "nm"},
                      {"name": "largest RMSF, %s" % labels[top], "value": v[top], "unit": "nm"},
                      {"name": "smallest RMSF, %s" % labels[v.index(min(v))],
                       "value": min(v), "unit": "nm"}]
    res["notes"].append("RMSF of %s about its average position over %d frames (%g to %g ps), "
                        "after a mass-weighted least-squares fit of each frame on %s of the "
                        "starting structure%s."
                        % (a.group, frames, first, last, fit,
                           "; per residue the mass-weighted root mean square of its atoms"
                           if a.per == "residue" else ""))
    res["notes"].append("Molecules were made whole before the fit" +
                        (", and followed across the periodic box (%d moves back)." % jumps
                         if jumps else "."))
    if len(set(where[i - 1][0] for i in used)) > 1:
        res["notes"].append("The group has several molecules: their motion relative to one "
                            "another is part of the RMSF, and for a liquid it grows with the "
                            "length of the run.")


def do_gyrate(a, calc, gmx, res):
    extra = {}
    f, atoms = selection_tool(a, calc, gmx, res, extra)
    if not a.group:
        raise Failure("gyrate needs --group")
    used = select(atoms, a.group)
    res["groups"] = [{"name": "group", "selection": a.group, "atoms": len(used)}]
    write_whole(gmx, atoms, extra, used)
    rows = [[float(v) for v in w[1:]] for w in
            run_mdanalysis(gmx, ["--gyrate", "whole.txt", "--traj", f["traj.xtc"]] + window(a)
                           + getattr(gmx, "system", []))
            if w[0] == "rg"]
    res["x"] = {"name": "time", "unit": "ps", "values": [r[0] for r in rows]}
    res["series"] = [{"name": name, "unit": "nm", "values": [r[k + 1] for r in rows]}
                     for k, name in enumerate(("Rg", "Rg about x", "Rg about y", "Rg about z"))]
    v = res["series"][0]["values"]
    res["summary"] = [{"name": "mean Rg", "value": sum(v) / len(v), "unit": "nm"},
                      {"name": "final Rg", "value": v[-1], "unit": "nm"}]
    res["notes"].append("Mass-weighted radius of gyration of %s. Molecules are made whole across "
                        "the box; up to 64 of them (the chains of a protein) are put next to each "
                        "other in the first frame and followed from there. For a group of separate "
                        "molecules it is the spread of the whole group." % a.group)


def chain_sizes(a, run, traj, extra_args, res, atoms, length="nm", time="ps"):
    """Rg and end-to-end distance of each chain of whole.txt (a molecule's chosen atoms),
    for GROMACS, ECCE-MD and LAMMPS alike."""
    rows = run_mdanalysis(run, ["--chains", "whole.txt", "--traj", traj] + window(a) + extra_args)
    chains, single = [int(w) for w in next(w for w in rows if w[0] == "chains")[1:3]]
    sizes = [[float(v) for v in w[1:6]] for w in rows if w[0] == "size"]
    res["groups"] = [{"name": "group", "selection": a.group, "atoms": atoms, "chains": chains}]
    res["x"] = {"name": "time", "unit": time, "values": [r[0] for r in sizes]}
    res["series"] = [{"name": "Rg", "unit": length, "values": [r[1] for r in sizes]},
                     {"name": "end-to-end distance", "unit": length, "values": [r[2] for r in sizes]}]
    n = float(len(sizes))
    mean = [sum(r[k] for r in sizes) / n for k in range(1, 5)]
    spread = [math.sqrt(max(0.0, mean[k + 2] - mean[k] ** 2)) for k in (0, 1)]
    res["summary"] = [{"name": "chains", "value": chains, "unit": ""},
                      {"name": "mean Rg", "value": mean[0], "unit": length},
                      {"name": "s.d. of Rg", "value": spread[0], "unit": length},
                      {"name": "mean end-to-end distance", "value": mean[1], "unit": length},
                      {"name": "s.d. of end-to-end distance", "value": spread[1], "unit": length},
                      {"name": "<Ree²>/<Rg²>", "value": mean[3] / mean[2] if mean[2] > 0 else float("nan"),
                       "unit": ""}]
    res["notes"].append("Each molecule of %s is a chain: its mass-weighted radius of gyration and the "
                        "distance from its first atom in the group to its last, made whole across the box. "
                        "The curves are the means over the %d chains; mean and s.d. are over chains and "
                        "frames. <Ree²>/<Rg²> is 6 for an ideal chain and 12 for a rod." % (a.group, chains))
    if single:
        res["notes"].append("%d molecules with a single atom in the group are left out." % single)


def do_chains(a, calc, gmx, res):
    extra = {}
    f, atoms = selection_tool(a, calc, gmx, res, extra)
    if not a.group:
        raise Failure("chains needs --group")
    used = select(atoms, a.group)
    write_whole(gmx, atoms, extra, used)
    chain_sizes(a, gmx, f["traj.xtc"], [], res, len(used))


def do_density(a, calc, gmx, res):
    f = need(calc, "traj.xtc")
    if not a.group:
        raise Failure("density needs --group")
    extra = {}
    atoms = topology(calc, gmx, extra)
    if a.dens != "charge" and shared(a, gmx, f, atoms, extra["pbc"], res):
        return
    say_if_missing(a, calc, gmx)
    ndx, made = make_groups(atoms, gmx.work, [a.group])
    res["groups"] = made
    axis = a.axis.upper()
    gmx.run(["density", "-s", tpr_of(calc), "-f", f["traj.xtc"], "-n", ndx,
             "-d", axis, "-sl", str(a.slices), "-dens", a.dens, "-o", "density.xvg"]
            + time_args(a), "%s\n" % made[0]["name"])
    cols, _, _, _ = read_xvg(os.path.join(gmx.work, "density.xvg"))
    unit = {"mass": "kg m⁻³", "number": "nm⁻³", "charge": "e nm⁻³",
            "electron": "e nm⁻³"}[a.dens]
    res["x"] = {"name": axis.lower(), "unit": "nm", "values": cols[0]}
    res["series"] = [{"name": "%s density" % a.dens, "unit": unit, "values": cols[1]}]
    v = cols[1]
    res["summary"] = [{"name": "mean density", "value": sum(v) / len(v), "unit": unit},
                      {"name": "maximum density", "value": max(v), "unit": unit},
                      {"name": "position of the maximum", "value": cols[0][v.index(max(v))],
                       "unit": "nm"}]
    res["notes"].append("%s density of %s in %d slices along %s, averaged over the "
                        "frames (gmx density; positions from the box origin)."
                        % (a.dens.capitalize(), a.group, a.slices, axis.lower()))


def hbond_sites(a, atoms, bonds, first, second):
    """The lines of mdanalysis --hbonds: donors with their hydrogens, acceptors.

    A hydrogen follows its donor, so a selection of oxygens alone has donors too."""
    donors = set(e.capitalize() for e in re.split(r"[\s,]+", a.donors) if e)
    acceptors = set(e.capitalize() for e in re.split(r"[\s,]+", a.acceptors) if e)
    hyd = {}
    for i, j in bonds:
        for d, h in ((i, j), (j, i)):
            if atoms[h][3] == "H" and atoms[d][3] in donors:
                hyd.setdefault(d, set()).add(h)
    lines, nd, na = ["atoms %d" % len(atoms)], 0, 0
    for i in sorted(first | second):
        side = (1 if i in first else 0) + (2 if i in second else 0)
        if i in hyd:
            nd += 1
            lines.append("donor %d %d %s" % (side, i, " ".join(str(h) for h in sorted(hyd[i]))))
        if atoms[i][3] in acceptors:
            na += 1
            lines.append("acceptor %d %d" % (side, i))
    return lines, nd, na


def do_residence(a, calc, gmx, res):
    f = need(calc, "traj.xtc")
    extra = {}
    atoms = topology(calc, gmx, extra)
    if not shared(a, gmx, f, atoms, extra["pbc"], res, extra):
        raise Failure(res["notes"].pop().split(": ", 1)[-1].rstrip("."))


def do_conductivity(a, calc, gmx, res):
    f = need(calc, "traj.xtc")
    extra = {}
    atoms = topology(calc, gmx, extra)
    if not shared(a, gmx, f, atoms, extra["pbc"], res, extra):
        raise Failure(res["notes"].pop().split(": ", 1)[-1].rstrip("."))


PRESSURES = ("Pres-XX", "Pres-YY", "Pres-ZZ", "Pres-XY", "Pres-XZ", "Pres-YZ")


def do_viscosity(a, calc, gmx, res):
    f = need(calc, "ener.edr")
    names = energy_terms(gmx, f["ener.edr"])
    wanted = PRESSURES + ("Temperature",) + (("Volume",) if "Volume" in names else ())
    if not all(p in names for p in wanted):
        raise Failure("ener.edr has no pressure tensor (Pres-XX, Pres-XY, ...)")
    times, cols, _ = energy_columns(gmx, f["ener.edr"], names, [names.index(p) for p in wanted])
    by = dict(zip(wanted, cols))
    volume = by["Volume"] if "Volume" in by else [box_volume(calc, gmx)] * len(times)
    with open(os.path.join(gmx.work, "pressures.txt"), "w") as h:
        for row in zip(times, volume, by["Temperature"], *[by[p] for p in PRESSURES]):
            h.write(" ".join("%.10g" % v for v in row) + "\n")
    viscosity(a, gmx, res, "ps", "mPa s")


def do_elastic(a, calc, gmx, res):
    raise Failure("ECCE sets up elastic constants for LAMMPS only")


def do_heat(a, calc, gmx, res):
    raise Failure("ECCE sets up the thermal conductivity for LAMMPS only")


def heat_gradient(said, res):
    """The temperature along the cell and the lines whose slope gives the value."""
    res["x"] = {"name": "position along the cell", "unit": "nm", "values": said["position"]}
    res["series"] = [{"name": "temperature", "unit": "K", "values": said["temperature"]},
                     {"name": "straight lines fitted", "unit": "K", "values": said["fitted"]}]
    unit = "W/(m K)"
    res["summary"] = [{"name": "thermal conductivity (gradient)", "value": said["value"], "unit": unit},
                      {"name": "error (5 blocks)", "value": said["error"], "unit": unit},
                      {"name": "largest temperature difference", "value": said["difference"], "unit": "K"},
                      {"name": "mean temperature", "value": said["mean"], "unit": "K"}]
    res["notes"] += [w[0].upper() + w[1:] + "." for w in said["warnings"]] + said["notes"]
    res["notes"].append("LAMMPS exchanged velocities between two layers half a cell apart, which moves a known heat. The value is "
                        "that heat, per time and area, over the slope of the temperature between the layers, without the layers of the exchange "
                        "and their neighbours. Used: %g to %g ps; the first 30 %% was left for the gradient to form. In a "
                        "crystal the value still grows with the length of the cell." % (said["start"], said["end"]))


def elastic(said, res):
    """The matrix as six curves over its rows, so that the .csv is the matrix with its errors."""
    names = ("xx", "yy", "zz", "yz", "xz", "xy")
    c, error = said["matrix"], said["error"]
    res["x"] = {"name": "row of the matrix (1-6: xx yy zz yz xz xy)", "unit": "", "values": [1, 2, 3, 4, 5, 6]}
    res["series"] = [{"name": "C(i,%d) %s" % (j + 1, names[j]), "unit": "GPa", "values": [c[i][j] for i in range(6)]} for j in range(6)]
    if error:
        res["series"] += [{"name": "error of C(i,%d)" % (j + 1), "unit": "GPa", "values": [error[i][j] for i in range(6)]} for j in range(6)]
    add = lambda name, value, err=None, unit="GPa": res["summary"].extend(
        [{"name": name, "value": value, "unit": unit}] + ([{"name": "error of " + name, "value": err, "unit": unit}] if err is not None else []))
    res["summary"] = []
    for name, pair in zip(("C11 (cubic)", "C12 (cubic)", "C44 (cubic)"), said["cubic"] or ()):
        add(name, *pair)
    if said["moduli"]:
        for k, what in enumerate(("bulk modulus", "shear modulus", "Young's modulus")):
            for n, how in enumerate(("Voigt", "Reuss", "Hill")):
                add("%s (%s)" % (what, how), said["moduli"][k][n], said["moduli_error"][k][n] if said["moduli_error"] and n == 2 else None)
        add("Poisson's ratio (Hill)", said["poisson"], unit="")
    if said["anisotropy"] is not None:
        add("anisotropy 2 C44/(C11-C12)", said["anisotropy"], unit="")
    add("smallest eigenvalue (stable if positive)", said["lowest"])
    add("largest stress before the strain", max(said["stress"], key=abs))
    if said["hot"]:
        add("mean temperature", said["temperature"], unit="K")
    res["notes"] += said["warnings"]
    res["notes"].append("Matrix in GPa, rows and columns xx yy zz yz xz xy, along x, y and z of the cell:")
    res["notes"] += ["  ".join("%.4g" % (x if abs(x) > 1e-6 else 0) + (" ± %.2g" % error[i][j] if error else "") for j, x in enumerate(row)) for i, row in enumerate(c)]
    if said["energy"]:
        res["notes"].append("Check, the diagonal from the energies instead of the stresses: " + "  ".join("%.4g" % x for x in said["energy"]))
    res["notes"].append("Strain ±%g %% in six directions, atoms relaxed in each cell, %s. The moduli are those of a solid of many "
                        "small crystals in all directions; Voigt is the upper limit, Reuss the lower, Hill their mean." % (
                            100 * said["strain"], "mean stresses at constant temperature (isothermal constants; the errors are from "
                            "five blocks of each cell's run)" if said["hot"] else "at 0 K"))


# --- analyses from code packs ---------------------------------------------------

def pack_parsers():
    """The parsers folders of the packs in use and ECCE's own, or [] without ecce_codefiles,
    which an installed ECCE keeps in scripts/ and not beside this program in bin/."""
    here = os.path.dirname(os.path.realpath(__file__))
    for d in (os.path.join(os.environ.get("ECCE_HOME") or here, "scripts"), os.path.join(here, "..", "scripts")):
        if d not in sys.path:
            sys.path.append(d)
    try:
        import ecce_codefiles
        return ecce_codefiles.part_dirs("parsers")
    except ImportError:
        return []


def pack_analyses():
    """{key: (label, path of its module)} of the parsers/*.mdanalysis of the packs."""
    out = {}
    for d in pack_parsers():
        for n in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if n.endswith(".mdanalysis"):
                with open(os.path.join(d, n), encoding="utf-8") as h:
                    said = dict(l.strip().split(None, 1) for l in h if l.strip() and l[0] != "#")
                if said.keys() >= {"key", "label", "module"} and said["key"] not in ANALYSES:
                    out.setdefault(said["key"], (said["label"], os.path.join(d, said["module"])))
    return out


def pack_module(path):
    import importlib.util
    folder = os.path.dirname(path)
    if folder not in sys.path:              # what the module itself imports
        sys.path.append(folder)
    spec = importlib.util.spec_from_file_location(os.path.splitext(os.path.basename(path))[0], path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def named_atoms(calc, open_gmx):
    """(molecule number, molecule name, residue, atom) of each atom of a GROMACS run:
    from the topology grompp wrote out, else by gmx from topol.tpr."""
    top = find_file(calc, "ecce_pp.top")
    if not top:
        extra = {}
        atoms = read_topology(open_gmx(), need(calc, "topol.tpr")["topol.tpr"], extra)
        return [(m, at[0], at[1], at[2]) for m, at in zip(extra["molecule"], atoms)]
    types, section, one, out, number = {}, "", None, [], 0
    with open(top, errors="replace") as h:
        for line in h:
            w = line.split(";", 1)[0].split()
            if not w or w[0].startswith("#"):
                continue
            if w[0].startswith("["):
                section = " ".join(w).strip("[ ]").lower()
            elif section == "moleculetype":
                one = types[w[0]] = []
            elif section == "atoms" and one is not None:
                one.append((w[3], w[4]))
            elif section == "molecules":
                if w[0] not in types:
                    raise Failure("ecce_pp.top has no molecule %s" % w[0])
                for _ in range(int(w[1])):
                    out.extend((number, w[0], residue, name) for residue, name in types[w[0]])
                    number += 1
    if not out:
        raise Failure("ecce_pp.top lists no molecules")
    return out


def heights(gmx, xtc, wanted, args):
    """(ps, [Lx, Ly, Lz], [z of each wanted atom]) of the frames, read as they come:
    a long run has too many numbers to keep them as text."""
    path = os.path.join(gmx.work, "heights.txt")
    with open(path, "w") as h:
        h.write("\n".join(str(i) for i in wanted) + "\n")
    argv = [find_mdanalysis(), "--heights", path, "--traj", xtc] + args
    gmx.commands.append(argv)
    with open(os.path.join(gmx.work, "heights.err"), "w+") as err:
        run = subprocess.Popen(argv, stdout=subprocess.PIPE, stderr=err, encoding="utf-8")
        box = None
        with run.stdout:
            for line in run.stdout:
                if line.startswith("frame "):
                    box = [float(x) for x in line.split()[1:]]
                elif line.startswith("note: "):
                    gmx.program_notes.append(line[6:].strip())
                elif box:
                    yield box[0], box[1:], [float(x) for x in line.split()]
                    box = None
        if run.wait() != 0:
            err.seek(0)
            why = err.read().strip().splitlines()
            raise Failure(why[-1].replace("mdanalysis: ", "") if why else "mdanalysis failed")


class Scratch(object):
    """Stands in for Gmx, which is looked for only when it is needed."""

    def __init__(self, a, work):
        self.a, self.work, self.commands, self.program_notes = a, work, [], []

    def gmx(self):
        gmx = Gmx(find_gmx(self.a.gmx), self.work, self.a.threads)
        gmx.commands = self.commands
        return gmx


def offers(a, calc, work):
    """The analyses of packs that fit this run, told from its atoms and first frame."""
    found = []
    xtc = find_file(calc, "traj.xtc")
    packs = pack_analyses() if xtc else {}
    if not packs:
        return found
    run = Scratch(a, work)
    try:
        atoms = named_atoms(calc, run.gmx)
        for key, (label, path) in packs.items():
            module = pack_module(path)
            picked = module.chosen(atoms)
            if picked and any(module.offered(picked, box, z)
                              for _, box, z in heights(run, xtc, picked, ["--max-frames", "1"])):
                found.append({"key": key, "label": label})
    except (Failure, OSError, ValueError, IndexError):
        pass                                # the run has the analyses ECCE itself has
    return found


def do_pack(a, calc, run, res):
    module = pack_module(pack_analyses()[a.analysis][1])
    xtc = need(calc, "traj.xtc")["traj.xtc"]
    atoms = named_atoms(calc, run.gmx)
    picked = module.chosen(atoms)
    if not picked:
        raise Failure("this run has no molecules that the analysis '%s' is for" % a.analysis)
    frames = heights(run, xtc, picked, ["--to", "%g" % a.end] if a.end is not None else [])
    try:
        said = module.result(atoms, picked, frames, a.begin)
    except ValueError as e:
        raise Failure(str(e))
    begin, times = said["begin"], said["times"]
    used = [k for k, t in enumerate(times) if t >= begin - 1e-6]
    if not used:
        raise Failure("the run ends at %g ps, before the start of the averages (%g ps)" % (times[-1], begin))
    time = [times[k] for k in used]
    res.update((k, said[k]) for k in ("x", "series", "plots", "begin"))
    res["summary"] = [dict(name=s["name"], unit=s["unit"], **statistics(time, [s["values"][k] for k in used]))
                      for s in said["series"]]
    res["notes"].append("Averages over %d frames from %.4g to %.4g ns; the first %.4g ns are left out. Errors from five "
                        "blocks." % (len(used), time[0] / 1000, time[-1] / 1000, begin / 1000))
    res["notes"] += said["notes"]


def box_volume(calc, gmx):
    """nm^3; the energy file has no volume when the box is constant."""
    xtc = find_file(calc, "traj.xtc")
    if xtc:
        with open(xtc, "rb") as h:          # magic, atoms, step, time, box; big-endian
            head = h.read(52)
        if len(head) == 52:
            v = struct.unpack(">4i9f", head)[4:]
            if v[0] * v[4] * v[8] > 0:
                return v[0] * v[4] * v[8]
    out, _ = gmx.run(["dump", "-s", tpr_of(calc)])
    rows = re.findall(r"^\s*box\[\s*\d\]=\{([^}]*)\}", out, re.M)[:3]
    if len(rows) < 3:
        raise Failure("topol.tpr does not tell the size of the box")
    return math.prod(float(rows[k].split(",")[k]) for k in range(3))


def viscosity(a, run, res, time, unit, heat=False):
    """From pressures.txt in the scratch directory; HEAT: the thermal conductivity from fluxes.txt."""
    name, of = ("thermal conductivity", "heat flux") if heat else ("viscosity", "pressure")
    chosen = []
    if a.plateau:
        try:
            lo, hi = (float(v) for v in a.plateau.replace(",", " ").split())
        except ValueError:
            raise Failure("--plateau needs two times, e.g. 5,10")
        chosen = ["--plateau-from", "%.10g" % lo, "--plateau-to", "%.10g" % hi]
    rows = run_mdanalysis(run, (["--thermal", "fluxes.txt"] if heat else ["--viscosity", "pressures.txt"]) + chosen + window(a))
    said = dict((w[0], w[1:]) for w in rows if w[0] not in ("lag", "warning"))
    lag = [[float(v) for v in w[1:]] for w in rows if w[0] == "lag"]
    value, error = (float(v) for v in said["green-kubo"])
    lo, hi = (float(v) for v in said["plateau"])
    res["x"] = {"name": "upper limit of the integral", "unit": time, "values": [r[0] for r in lag]}
    res["series"] = [{"name": "running integral", "unit": unit, "values": [r[1] for r in lag]}]
    res["plateau"] = [lo, hi]
    res["summary"] = [{"name": name + " (Green-Kubo)", "value": value, "unit": unit}]
    if error >= 0:
        res["summary"].append({"name": "error (5 blocks)", "value": error, "unit": unit})
    res["summary"] += [
        {"name": "check: %s (Einstein)" % name, "value": float(said["einstein"][0]), "unit": unit},
        {"name": "plateau from", "value": lo, "unit": time},
        {"name": "plateau to", "value": hi, "unit": time},
        {"name": "correlation time of the " + of, "value": float(said["decay"][0]), "unit": time},
        {"name": "mean temperature", "value": float(said["temperature"][0]), "unit": "K" if time == "ps" else ""}]
    for w in rows:
        if w[0] == "warning":
            text = " ".join(w[1:])
            res["notes"].append(text[0].upper() + text[1:] + ".")
    res["notes"].append("The %s is the mean of the running integral over the plateau, %%g to %%g %%s%%s. The "
                        "integral is of the correlation of the %s. The error is the spread of 5 blocks of the run."
                        % (name, "heat flux with itself, averaged over x, y and z" if heat else
                           "pressure tensor with itself, averaged over its five independent shear components")
                        % (lo, hi, time, "" if a.plateau else ", chosen from the correlation time"))
    n, start, end = said["values"]
    res["notes"].append("%s %s from %s to %s %s, one every %s %s."
                        % (n, "heat fluxes" if heat else "pressures", start, end, time, said["interval"][0], time))


def do_hbond(a, calc, gmx, res):
    described = isinstance(gmx, Described)
    f = None if described else need(calc, "traj.xtc")
    ref = a.ref or a.group
    if not ref:
        raise Failure("hbond needs --ref")
    if not a.distance > 0 or not 0 < a.angle <= 180:
        raise Failure("the distance must be positive and the angle between 0 and 180 degrees")
    if a.pairs < 0:
        raise Failure("--pairs cannot be negative")
    top = {}
    if described:
        f, atoms = gmx.selection(a, res, top)
    else:
        atoms = topology(calc, gmx, top)
    first = set(i - 1 for i in select(atoms, ref))
    second = set(i - 1 for i in select(atoms, a.sel)) if a.sel else first
    res["groups"] = [{"name": "first", "selection": ref, "atoms": len(first)}]
    if a.sel:
        res["groups"].append({"name": "second", "selection": a.sel, "atoms": len(second)})
    lines, donors, acceptors = hbond_sites(a, atoms, top["bonds"], first, second)
    if not donors:
        raise Failure("the selection has no donor: no %s atom with a hydrogen bonded to it"
                      % " or ".join(a.donors.split()))
    if not acceptors:
        raise Failure("the selection has no acceptor (%s)" % " or ".join(a.acceptors.split()))
    with open(os.path.join(gmx.work, "sites.txt"), "w") as h:
        h.write("\n".join(lines) + "\n")
    times, counts, lags, corr, pairs = [], [], [], [], []
    state, life, even, stride, total = "none", 0.0, True, 1, 0
    for w in run_mdanalysis(gmx, ["--hbonds", "sites.txt", "--traj", f["traj.xtc"],
                                  "--distance", "%.10g" % a.distance, "--angle",
                                  "%.10g" % a.angle, "--pairs", str(a.pairs)] +
                            (["--no-pbc"] if top["pbc"] == "no" else []) + window(a) +
                            getattr(gmx, "system", [])):
        if w[0] == "frame":
            times.append(float(w[1]))
            counts.append(int(w[2]))
        elif w[0] == "lag":
            lags.append(float(w[1]))
            corr.append(float(w[2]))
        elif w[0] == "pair":
            pairs.append([int(v) for v in w[1:5]] + [float(v) for v in w[5:7]])
        elif w[0] == "lifetime":
            state, life = w[1], float(w[2])
        elif w[0] == "even":
            even = w[1] == "1"
        elif w[0] == "stride":
            stride = int(w[1])
        elif w[0] == "total":
            total = int(w[1])

    res["x"] = {"name": "time", "unit": "ps", "values": times}
    res["series"] = [{"name": "hydrogen bonds", "unit": "", "values": counts}]
    if lags:
        res["correlation"] = {"x": {"name": "lag time", "unit": "ps", "values": lags},
                              "series": [{"name": "C(t)", "unit": "", "values": corr}]}
    where = places(atoms)

    def label(i):
        return "%s %d %s" % (atoms[i][1], where[i][2], atoms[i][2])
    columns = [("donor", ""), ("hydrogen", ""), ("acceptor", ""), ("occupancy", "%"),
               ("mean distance", "nm"), ("mean angle", "°"), ("donor atom", ""),
               ("hydrogen atom", ""), ("acceptor atom", "")]
    res["table"] = {
        "columns": [{"name": n, "unit": u} for n, u in columns],
        "rows": [[label(d), label(h), label(x), 100.0 * n / len(times), dist, angle,
                  d + 1, h + 1, x + 1] for d, h, x, n, dist, angle in pairs],
        "total": total}
    res["lifetime"] = {"state": state, "value": life if state != "none" else None, "unit": "ps",
                       "definition": "intermittent"}
    res["summary"] = [{"name": "mean number of hydrogen bonds",
                       "value": sum(counts) / len(counts), "unit": ""},
                      {"name": "different donor-hydrogen-acceptor pairs", "value": total,
                       "unit": ""}]
    if state != "none":
        res["summary"].append({"name": "lifetime" if state == "value" else
                               "lifetime %s than" % state, "value": life, "unit": "ps"})
    if total > len(pairs):
        res["notes"].append("The table shows the %d pairs with the highest occupancy of %d."
                            % (len(pairs), total))
    res["notes"].append("Hydrogen bonds %s over %d frames (%g to %g ps): donor-acceptor "
                        "distance at most %g nm, hydrogen-donor-acceptor angle at most %g°, "
                        "nearest periodic image; donor elements %s, acceptor elements %s."
                        % ("within %s" % ref if not a.sel else "between %s and %s" % (ref, a.sel),
                           len(times), times[0], times[-1], a.distance, a.angle,
                           a.donors, a.acceptors))
    if state != "none":
        res["notes"].append("The lifetime is the time at which C(t) falls to 1/e; C(t) is the "
                            "share of the bonds present at one time that are present a time t "
                            "later, also when broken in between (intermittent definition).")
    if state == "shorter":
        res["notes"].append("C(t) is below 1/e after one frame: save frames more often to "
                            "resolve the lifetime.")
    elif state == "longer":
        res["notes"].append("C(t) stays above 1/e up to half the length of the run.")
    elif not even:
        res["notes"].append("The frames are not evenly spaced in time: no lifetime.")
    elif total:
        res["notes"].append("Too few frames for a lifetime.")
    if stride > 1 and lags:
        res["notes"].append("C(t) was taken over one in %d of the hydrogens, to limit the "
                            "memory used." % stride)


# The analyses of the atoms' names and places; hbond and the others need no gmx for them.
OF_TRAJECTORY = ("rdf", "rms", "rmsf", "gyrate", "chains", "density", "hbond", "residence", "conductivity")


def needs_gmx(calc, given):
    """{analysis: why it cannot be done here}, empty where gmx is installed."""
    try:
        find_gmx(given)
        return {}
    except Failure:
        pass
    here = "GROMACS, which is not installed on this computer"
    why = {"density:charge": "The charge density is computed by %s. Number and mass density "
                             "need no GROMACS." % here}
    if run_pbc(calc) != "xyz":
        for k in ("rdf", "density"):
            why[k] = "The box is not periodic in x, y and z: this needs %s." % here
    if not find_file(calc, "ecce_pp.top"):
        for k in OF_TRAJECTORY:
            why[k] = ("The atoms of this run are listed only in topol.tpr, which can be read "
                      "only with %s. Runs made with this version of ECCE need no GROMACS here." % here)
    return why


def do_groups(a, calc, gmx, res):
    missing = needs_gmx(calc, gmx.given)
    if missing:
        res["needs_gmx"] = missing
    res["groups"] = group_names(topology(calc, gmx))
    for n in ("traj.xtc", "ener.edr"):
        if not find_file(calc, n):
            res["notes"].append(why_missing(calc, n))


# --- ECCE-MD ------------------------------------------------------------------

class EcceMd(object):
    """The files of a run of ecce-md, in its calculation or run directory. Stands
    in for Gmx where run_mdanalysis needs a scratch directory."""

    title = "an ECCE-MD"
    analyses = ("rdf", "energy", "density", "residence", "conductivity", "chains")
    length, time = "nm", "ps"
    mass = 1.66053906660                    # u/nm^3 to kg/m^3
    densities = {"number": "nm⁻³", "mass": "kg m⁻³"}
    system = []                             # what mdanalysis needs besides the trajectory

    def __init__(self, calc):
        self.work, self.commands, self.program_notes = None, [], []
        self.files = {}
        for d in (os.path.join(calc, "Outputs"), os.path.join(calc, "Inputs"), calc):
            names = sorted(os.listdir(d)) if os.path.isdir(d) else []
            for n in ("eccemd.gro", "eccemd.mdin", "eccemd.mdout"):
                # An imported run keeps the names its files had.
                own = [] if n == "eccemd.gro" else [m for m in names if m.endswith(n[6:])]
                for m in [n] + own:
                    p = os.path.join(d, m)
                    if n not in self.files and os.path.isfile(p) and os.path.getsize(p) > 0:
                        self.files[n] = p
        self.calc = calc
        if "eccemd.mdin" in self.files:
            with open(self.files["eccemd.mdin"], errors="replace") as h:
                if any(line.startswith("# ecce-beads ") for line in h):
                    self.reduce()

    def reduce(self):
        """The numbers of this run are in reduced units, and stay in them."""
        self.length, self.time, self.mass = "σ", "τ", 1
        self.densities = {"number": "σ⁻³", "mass": "m σ⁻³"}

    def need(self, name):
        if name in self.files:
            return self.files[name]
        if name == "eccemd.gro":
            why = why_missing(self.calc, name)
            if "larger than" in why:
                raise Failure(why)
            raise Failure("eccemd.gro, the trajectory, is not stored with this calculation: "
                          "the run wrote none, was stopped before its end, or has not ended. "
                          "It may still be in the run directory (ecce-fetch).")
        raise Failure("%s is not stored with this calculation" % name)

    def trajectory(self):
        return self.need("eccemd.gro")

    def production(self):
        """Where the averages of the run start (its MDPRODSTART), or None."""
        if "eccemd.mdout" in self.files:
            with open(self.files["eccemd.mdout"], errors="replace") as h:
                for line in h:
                    found = re.match(r"averages from step \d+, (\S+) (?:ps|tau)", line)
                    if found:
                        return float(found.group(1))
                    if line.split()[:2] == ["step", "time"]:
                        break
        return None

    def from_production(self, a, res):
        """An equilibration is not averaged, unless a start time asks for it."""
        start = self.production() if a.begin is None else None
        if start:
            a.begin = start
            res["notes"].append("The equilibration, before %g %s, is left out; the start time 0 "
                                "includes it." % (start, self.time))

    def atoms(self):
        """As read_topology: from the first frame, and the "# ecce-" comments of
        the input for masses and elements."""
        types, kinds = {}, {}
        with open(self.need("eccemd.mdin"), errors="replace") as h:
            for w in (line.split() for line in h):
                if w[:2] == ["#", "ecce-type"] and len(w) == 5:
                    types[w[2][:5]] = (float(w[3]), w[4])
                elif w[:2] == ["#", "ecce-atom"] and len(w) > 3:
                    kinds[w[3][:5]] = w[3]
                elif w[:2] == ["#", "ecce-beads"] and len(w) == 5:
                    kinds[w[2][:5]] = w[2]
        if not types:
            raise Failure("the input of this run does not say the masses of its atoms "
                          "(# ecce-type lines): run it again with this version of ECCE")
        out, last, mol, index = [], None, 0, 0
        with open(self.need("eccemd.gro"), errors="replace") as h:
            h.readline()
            try:
                for _ in range(int(h.readline())):
                    line = h.readline()
                    if line[:10] != last:
                        last, mol, index = line[:10], mol + 1, 0
                    kind, name = line[5:10].strip(), line[10:15].strip()
                    kind = kinds.get(kind, kind)
                    mass, element = types[name]
                    out.append((kind, kind, name, element, mass, index, 0, mol, 1))
                    index += 1
            except (ValueError, KeyError):
                raise Failure("cannot read the first frame of eccemd.gro")
        return out

    def do_groups(self, a, res):
        res["groups"] = group_names(self.atoms())
        res["units"] = {"length": self.length, "time": self.time}

    def do_chains(self, a, res):
        if not a.group:
            raise Failure("chains needs --group")
        atoms = self.atoms()
        used = select(atoms, a.group)
        self.from_production(a, res)
        #  No bonds: the code lists none, so a chain goes from one chosen atom to the next.
        with open(os.path.join(self.work, "whole.txt"), "w") as h:
            h.write("natoms %d\n" % len(atoms))
            h.writelines("atom %d %d %.9g\n" % (i, atoms[i - 1][7], atoms[i - 1][4]) for i in used)
        chain_sizes(a, self, self.trajectory(), self.system, res, len(used), self.length, self.time)

    def do_rdf(self, a, res):
        if not a.ref or not a.sel:
            raise Failure("rdf needs --ref and --sel")
        if a.surf:
            raise Failure("--surf needs GROMACS")
        atoms = self.atoms()
        nm = self.length
        ref, sel = select(atoms, a.ref), select(atoms, a.sel)
        self.from_production(a, res)
        res["groups"] = [{"name": n, "selection": s, "atoms": len(i)}
                         for n, s, i in (("ref", a.ref, ref), ("sel", a.sel, sel))]
        with open(os.path.join(self.work, "groups.txt"), "w") as h:
            h.write("atoms %d\n" % len(atoms))
            for key, idx in (("ref", ref), ("sel", sel)):
                h.write("%s %s\n" % (key, " ".join(str(i - 1) for i in idx)))
        rows = run_mdanalysis(self, ["--rdf", "groups.txt", "--traj", self.trajectory(),
                                     "--bin", "%g" % a.bin, "--rmax", "%g" % a.rmax] + window(a) + self.system)
        r, g, c = ([float(w[k]) for w in rows if w[0] == "rdf"] for k in (1, 2, 3))
        res["x"] = {"name": "r", "unit": nm, "values": r}
        res["series"] = [{"name": "g(r)", "unit": "", "values": g},
                         {"name": "cn(r)", "unit": "", "values": c}]
        res["summary"] = first_peak_and_minimum(r, g, c, nm)
        res["notes"].append("g(r) of %s (%d atoms) around %s (%d atoms); cn(r) is the number of "
                            "%s atoms within r of one %s atom, those of its own molecule included."
                            % (a.sel, len(sel), a.ref, len(ref), a.sel, a.ref))
        said = dict((w[0], w[1:]) for w in rows if w[0] != "rdf")
        self.frames_note(said, res)
        if int(said["stride"][0]) > 1:
            res["notes"].append("Only every %s-th frame was used, for speed." % said["stride"][0])
        if a.rmax > float(said["rmax"][0]) + 1e-6:
            res["notes"].append("r ends at %.3g %s, half the shortest edge of the box."
                                % (float(said["rmax"][0]), nm))

    def do_residence(self, a, res):
        if not a.ref or not a.sel:
            raise Failure("residence needs --ref (the centre, Na+) and --sel (one atom of each "
                          "solvent molecule, the water O)")
        atoms = self.atoms()
        ref, sel = select(atoms, a.ref), select(atoms, a.sel)
        self.from_production(a, res)
        res["groups"] = [{"name": n, "selection": s, "atoms": len(i)}
                         for n, s, i in (("ref", a.ref, ref), ("sel", a.sel, sel))]
        with open(os.path.join(self.work, "groups.txt"), "w") as h:
            h.write("atoms %d\n" % len(atoms))
            for key, idx in (("ref", ref), ("sel", sel)):
                h.write("%s %s\n" % (key, " ".join(str(i - 1) for i in idx)))
        nm, cutoff = self.length, a.cutoff
        if cutoff <= 0:
            rows = run_mdanalysis(self, ["--rdf", "groups.txt", "--traj", self.trajectory(),
                                         "--bin", "%g" % a.bin, "--rmax", "%g" % a.rmax]
                                  + window(a) + self.system)
            r, g, c = ([float(w[k]) for w in rows if w[0] == "rdf"] for k in (1, 2, 3))
            low = [m["value"] for m in first_peak_and_minimum(r, g, c)
                   if m["name"] == "first minimum position"]
            if not low:
                raise Failure("g(r) has no first minimum to take the shell from; give --cutoff")
            cutoff = low[0]
            res["notes"].append("Cut-off %.3g %s: the first minimum of g(r)." % (cutoff, nm))
        rows = run_mdanalysis(self, ["--residence", "groups.txt", "--traj", self.trajectory(),
                                     "--cutoff", "%g" % cutoff, "--tstar", "%g" % a.tstar]
                              + window(a) + self.system)
        said = dict((w[0], w[1:]) for w in rows if w[0] != "lag")
        lag = [(float(w[1]), float(w[2])) for w in rows if w[0] == "lag"]
        t, tu = self.time, self.time
        res["x"] = {"name": "time", "unit": t, "values": [p[0] for p in lag]}
        res["series"] = [{"name": "shell membership C(t)", "unit": "", "values": [p[1] for p in lag]}]
        dt = float(said["interval"][0])
        n = said["frames"][0]
        res["summary"] = []
        if said["residence"][0] == "value":
            res["summary"].append({"name": "mean residence time", "value": float(said["residence"][1]),
                                   "unit": tu})
            res["summary"].append({"name": "fit range", "value": "%s to %s %s" % tuple(
                ["%g" % float(v) for v in said["fit"]] + [tu]), "unit": ""})
            if said["coarse"][0] == "1":
                res["notes"].append("The frames are %g %s apart, too coarse for this residence time "
                                    "(under three frames): save frames closer together." % (dt, tu))
            if said["short"][0] == "1":
                res["notes"].append("The run is too short for this residence time (it is more than "
                                    "a third of the run): lengthen the run.")
        else:
            res["notes"].append("C(t) falls too fast (or has too few points above 0.135) for a "
                                "residence time: save frames closer together, or use a larger "
                                "cut-off.")
        res["summary"] += [{"name": "cut-off", "value": cutoff, "unit": nm},
                           {"name": "t* (absence allowed)", "value": a.tstar, "unit": tu},
                           {"name": "molecules that were in the shell", "value": int(said["molecules"][0]),
                            "unit": ""},
                           {"name": "mean number in the shell of one centre",
                            "value": float(said["shell"][0]) / len(ref),
                            "unit": ""}]
        res["notes"].append("Residence of %s atoms in the shell of %s: C(t) is the share of those "
                            "in the shell at one time still there a time t later, leaving for "
                            "no more than t* allowed (Impey, Madden, McDonald 1983); the time "
                            "is from exp(-t/tau) fitted where C(t) is at least 0.135."
                            % (a.sel, a.ref))
        self.frames_note(dict(said, frames=[n] + said["frames"][1:]), res)

    def charges(self):
        """Charge in e of every atom of the run as its files tell it; None if they do not."""
        return None

    def molecules(self):
        return [at[7] for at in self.atoms()]

    def ions(self, a, atoms, ref, sel, res):
        """The ions of the two selections, an ion being the chosen atoms of one molecule, and the
        charge of each: typed, else the sum over its atoms rounded to a whole number, else +1 and -1."""
        mol, q = self.molecules(), self.charges()
        typed = (a.charge_ref, a.charge_sel)
        out, told = [], []
        for kind, idx in ((0, ref), (1, sel)):
            groups = {}
            for i in idx:
                groups.setdefault(mol[i - 1], []).append(i - 1)
            for atoms_of in groups.values():
                if typed[kind] is not None:
                    charge, how = typed[kind], "typed"
                elif q is not None:
                    raw = sum(q[i] for i in atoms_of)
                    charge, how = float(round(raw)), "topology"
                    if charge == 0:
                        raise Failure("the %s have no net charge in the topology (%.3g e): choose whole ions"
                                      % ("cations" if kind == 0 else "anions", raw))
                    if abs(raw - charge) > 0.02:
                        how = "scaled %.3g" % raw
                else:
                    charge, how = (1.0, -1.0)[kind], "assumed"
                out.append((kind, charge, atoms_of))
                told.append((kind, atoms[atoms_of[0]][1] or atoms[atoms_of[0]][2], charge, how))
        path = os.path.join(self.work, "ions.txt")
        with open(path, "w") as h:
            for kind, charge, atoms_of in out:
                h.write("%s %g %s\n" % ("sel" if kind else "ref", charge, " ".join(
                    "%d %g" % (i, atoms[i][4] or 1.0) for i in atoms_of)))
        seen, parts, hows = set(), [], set()
        for kind, name, charge, how in told:
            if (kind, name, charge) not in seen:
                seen.add((kind, name, charge))
                parts.append("%s %+g" % (name, charge))
            hows.add("topology" if how.startswith("scaled") else how)
        scaled = sorted(set(h.split()[1] for _, _, _, h in told if h.startswith("scaled")))
        if hows == {"topology"}:
            note = "Charges used: %s, from the topology of the run." % ", ".join(parts)
        elif hows == {"typed"}:
            note = "Charges used: %s, as typed." % ", ".join(parts)
        elif hows == {"assumed"}:
            note = ("Charges used: %s, ASSUMED: this run's files do not give charges, so type the "
                    "real ones (cations and anions) if they are not +1 and -1." % ", ".join(parts))
        else:
            note = "Charges used: %s, from the topology where it has them, otherwise as typed." % ", ".join(parts)
        if scaled:
            note += (" The topology has scaled charges (sum over an ion %s e); the formal, rounded "
                     "charge was used." % ", ".join(scaled))
        res["notes"].append(note)
        return path

    def do_conductivity(self, a, res):
        if not a.ref or not a.sel:
            raise Failure("conductivity needs --ref (the cations, e.g. Na+) and --sel (the anions, "
                          "e.g. Cl-); an ion of several atoms is all its atoms in the selection")
        if not a.temperature or a.temperature <= 0:
            raise Failure("conductivity needs --temperature in K")
        if self.length != "nm":
            raise Failure("a conductivity in S/m needs real units, not the reduced units of this run")
        atoms = self.atoms()
        ref, sel = select(atoms, a.ref), select(atoms, a.sel)
        self.from_production(a, res)
        res["groups"] = [{"name": n, "selection": s, "atoms": len(i)}
                         for n, s, i in (("ref", a.ref, ref), ("sel", a.sel, sel))]
        with open(os.path.join(self.work, "groups.txt"), "w") as h:
            h.write("atoms %d\n" % len(atoms))
            for key, idx in (("ref", ref), ("sel", sel)):
                h.write("%s %s\n" % (key, " ".join(str(i - 1) for i in idx)))
        ions = self.ions(a, atoms, ref, sel, res)
        rows = run_mdanalysis(self, ["--conductivity", "groups.txt", "--traj", self.trajectory(),
                                     "--temperature", "%g" % a.temperature,
                                     "--ions", ions] + window(a) + self.system)
        said = dict((w[0], w[1:]) for w in rows if w[0] not in ("msd", "warning"))
        msd = [[float(v) for v in w[1:]] for w in rows if w[0] == "msd"]
        t, nm = self.time, self.length
        res["x"] = {"name": "lag time", "unit": t, "values": [m[0] for m in msd]}
        res["series"] = [{"name": "cations", "unit": nm + "²", "values": [m[1] for m in msd]},
                         {"name": "anions", "unit": nm + "²", "values": [m[2] for m in msd]},
                         {"name": "total charge (per ion)", "unit": nm + "²", "values": [m[3] for m in msd]}]
        ne, ne_err = (float(v) for v in said["nernst-einstein"])
        co, co_err = (float(v) for v in said["collective"])
        res["summary"] = [
            {"name": "conductivity, Nernst-Einstein", "value": ne, "unit": "S/m"},
            {"name": "conductivity, collective", "value": co, "unit": "S/m"}]
        if ne_err >= 0:
            res["summary"] += [{"name": "error, Nernst-Einstein (5 blocks)", "value": ne_err, "unit": "S/m"},
                               {"name": "error, collective (5 blocks)", "value": co_err, "unit": "S/m"}]
        d_unit = "10⁻⁵ cm²/s" if nm == "nm" else ""
        res["summary"] += [
            {"name": "transference number of the cations", "value": float(said["transference"][0]), "unit": ""},
            {"name": "transference number of the anions", "value": float(said["transference"][1]), "unit": ""},
            {"name": "diffusion coefficient of the cations", "value": float(said["diffusion"][0]) * 1000, "unit": d_unit},
            {"name": "diffusion coefficient of the anions", "value": float(said["diffusion"][1]) * 1000, "unit": d_unit},
            {"name": "cations", "value": int(said["ions"][0]), "unit": ""},
            {"name": "anions", "value": int(said["ions"][1]), "unit": ""}]
        res["notes"].append("Fit range %g to %g %s." % (float(said["fit"][0]), float(said["fit"][1]), t))
        for w in rows:
            if w[0] == "warning":
                res["notes"].append(" ".join(w[1:]).capitalize() + ".")
        res["notes"].append("The conductivity is from the mean-square displacement of the ions, fitted as a "
                            "straight line over the last three quarters of the lags: Nernst-Einstein from "
                            "each kind of ion alone, collective from the displacement of the total charge, "
                            "which includes how the ions move together. The error is the spread of 5 "
                            "blocks of the run. An ion with several atoms moves as the centre of mass of the "
                            "atoms chosen.")
        self.frames_note(said, res)

    def frames_note(self, said, res):
        n, start, end = said["frames"]
        res["notes"].append("%s frames from %s to %s %s." % (n, start, end, self.time))
        if self.length != "nm":
            res["notes"].append("Reduced Lennard-Jones units: lengths in σ, times in τ, masses in "
                                "that of a bead.")

    def do_density(self, a, res):
        if not a.group:
            raise Failure("density needs --group")
        if a.dens == "charge":
            raise Failure("the charge density needs a GROMACS run; choose number or mass")
        atoms = self.atoms()
        idx = select(atoms, a.group)
        self.from_production(a, res)
        res["groups"] = [{"name": "group", "selection": a.group, "atoms": len(idx)}]
        # u/nm^3 to kg/m^3.
        weight = [atoms[i - 1][4] * self.mass if a.dens == "mass" else 1 for i in idx]
        with open(os.path.join(self.work, "groups.txt"), "w") as h:
            h.write("atoms %d\n" % len(atoms))
            for i, w in zip(idx, weight):
                h.write("weight %d %.10g\n" % (i - 1, w))
        rows = run_mdanalysis(self, ["--profile", "groups.txt", "--traj", self.trajectory(),
                                     "--axis", a.axis, "--slices", str(a.slices)] + window(a) + self.system)
        said = dict((w[0], w[1:]) for w in rows if w[0] != "slice")
        v = [float(w[1]) for w in rows if w[0] == "slice"]
        length = float(said["length"][0])
        x = [(k + 0.5) * length / len(v) for k in range(len(v))]
        unit = self.densities[a.dens]
        res["x"] = {"name": a.axis, "unit": self.length, "values": x}
        res["series"] = [{"name": "%s density" % a.dens, "unit": unit, "values": v}]
        res["summary"] = [{"name": "mean density", "value": sum(v) / len(v), "unit": unit},
                          {"name": "maximum density", "value": max(v), "unit": unit},
                          {"name": "position of the maximum", "value": x[v.index(max(v))],
                           "unit": self.length}]
        res["notes"].append("%s density of %s in %d slices along %s; a slice is a fixed part of "
                            "the box, whose mean size is drawn, and lies parallel to its faces."
                            % (a.dens.capitalize(), a.group, a.slices, a.axis))
        self.frames_note(said, res)

    UNITS = {"temperature": "K", "pressure": "bar", "volume": "nm³", "density": "kg m⁻³"}
    REDUCED = {"temperature": "ε/k", "pressure": "ε/σ³", "volume": "σ³", "density": "σ⁻³"}

    def do_energy(self, a, res):
        """The columns of the table in the output, by its own heading."""
        heads, rows = [], []
        with open(self.need("eccemd.mdout"), errors="replace") as h:
            for w in (line.split() for line in h):
                if w[:2] == ["step", "time"]:
                    heads, rows = w, []
                elif heads and len(w) == len(heads):
                    try:
                        rows.append([float(x) for x in w])
                    except ValueError:
                        pass
                elif heads and rows and not w:
                    break
        if not rows:
            raise Failure("the output of this run has no table of energies against time")
        # The rows of beads end with their number; their energies are given per bead.
        beads = heads[-1] == "beads" and rows[0][-1]
        if beads:
            heads = heads[:-1]
        names = [n.upper() if n == "lj" else n.capitalize() for n in heads[2:]]
        units, scales = [], []
        for head in heads[2:]:
            if beads:
                units.append(self.REDUCED.get(head, "ε"))
                scales.append(1 / beads if units[-1] == "ε" else 1)
            else:
                units.append(self.UNITS.get(head, pretty_unit("kJ/mol")))
                scales.append(1000 if head == "density" else 1)   # g/cm^3 to kg/m^3
        table = [[r[1]] + [s * x for s, x in zip(scales, r[2:])] for r in rows]
        self.energy_result(a, res, names, units, table)
        if beads and a.terms:
            res["notes"].append("Reduced Lennard-Jones units; energies are per bead.")

    def energy_result(self, a, res, names, units, rows):
        """The energy analysis of a table, for every code that has one: the names
        and units of its terms, and rows of [time, value of each term]."""
        res["terms"] = names
        if not a.terms:
            res["notes"].append("%d terms; choose some with --terms" % len(names))
            return
        rows = [r for r in rows if (a.begin is None or r[0] >= a.begin - 1e-6) and
                (a.end is None or r[0] <= a.end + 1e-6)]
        if not rows:
            raise Failure("the run has no energies in this time")
        # The curve keeps the equilibration; only the averages start at production
        # (a start time given by the user, 0 too, cuts both).
        start = self.production() if a.begin is None else None
        first = start if start else (a.begin or 0)
        if start:
            res["begin"] = start
        res["averages_from"] = first
        time = [r[0] for r in rows]
        res["x"] = {"name": "time", "unit": self.time, "values": time}
        res["series"], res["summary"] = [], []
        for want in (t.strip() for t in a.terms.split(",") if t.strip()):
            k = next((i for i, n in enumerate(names) if n.lower() == want.lower()), None)
            if k is None:
                raise Failure("the run has no term '%s' (it has: %s)" % (want, ", ".join(names)))
            v = [r[k + 1] for r in rows]
            res["series"].append({"name": names[k], "unit": units[k], "values": v})
            kept = [i for i, t in enumerate(time) if t >= first - 1e-6] or list(range(len(time)))
            res["summary"].append(dict(statistics([time[i] for i in kept], [v[i] for i in kept]),
                                       name=names[k], unit=units[k]))
        res["notes"].append("Averages over the rows of the output's table; the error estimate is "
                            "that of the means of five blocks, the drift a least-squares line's "
                            "change from start to end.")


class Described(EcceMd):
    """A run of a code that describes itself: <code>.mdsystem beside its parsers
    names the trajectory, the input and the script that prints what the atoms
    are (ecce-mdsystem 1, include/util/MdSystem.H)."""

    def __init__(self, calc, offer, folder):
        self.work, self.commands, self.calc = None, [], calc
        self.program_notes = []
        self.offer, self.folder, self.files, self.described = offer, folder, {}, None
        self.title = "a " + offer["code"]
        self.analyses = offer["analyses"].split()
        if "rdf" in self.analyses:      # same groups and trajectory as the g(r)
            self.analyses += ["residence", "conductivity"]
        for d in (os.path.join(calc, "Outputs"), os.path.join(calc, "Inputs"), calc):
            names = os.listdir(d) if os.path.isdir(d) else []
            ending = os.path.splitext(offer["input"])[1]
            for key, wanted in (("trajectory", [offer["trajectory"]]),
                                ("output", [offer.get("output", offer["input"])]),
                                ("input", [offer["input"]] + sorted(n for n in names if n.endswith(ending)))):
                for n in wanted:
                    p = os.path.join(d, n)
                    if key not in self.files and os.path.isfile(p) and os.path.getsize(p) > 0:
                        self.files[key] = p

    def need(self, key):
        if key in self.files:
            return self.files[key]
        why = why_missing(self.calc, self.offer[key])
        if "larger than" in why:
            raise Failure(why)
        raise Failure("%s, the %s, is not stored with this calculation; it may still be in the "
                      "run directory (ecce-fetch)" % (self.offer[key], key))

    def trajectory(self):
        return self.need("trajectory")

    def production(self):
        """From the stage line of the input; a dump counts steps."""
        with open(self.need("input"), errors="replace") as h:
            found = re.search(r"^# ecce-stage production from step (\d+)", h.read(), re.M)
        return int(found.group(1)) * self.step if found else None

    def do_viscosity(self, a, res):
        r = subprocess.run([sys.executable, os.path.join(self.folder, self.offer["pressures"]),
                            self.need("output")], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if r.returncode != 0:
            why = r.stderr.decode("utf-8", "replace").strip().splitlines()
            raise Failure(why[-1] if why else "the output of this run cannot be read")
        lines = r.stdout.decode("utf-8", "replace").splitlines(True)
        if lines[0] == "reduced\n":
            self.length, self.time = "σ", "τ"
        start = [float(l.split()[1]) for l in lines if l.startswith("production ")]
        self.production = lambda: start[0] if start else None
        self.from_production(a, res)
        with open(os.path.join(self.work, "pressures.txt"), "w") as h:
            h.writelines(l for l in lines if not l.startswith("production "))
        viscosity(a, self, res, self.time, "mPa s" if self.length == "nm" else "√(mε)/σ²")

    def do_elastic(self, a, res):
        r = subprocess.run([sys.executable, os.path.join(self.folder, self.offer["elastic"]),
                            self.need("output")], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if r.returncode != 0:
            why = r.stderr.decode("utf-8", "replace").strip().splitlines()
            raise Failure(why[-1] if why else "the output of this run cannot be read")
        elastic(json.loads(r.stdout.decode("utf-8")), res)

    def do_heat(self, a, res):
        r = subprocess.run([sys.executable, os.path.join(self.folder, self.offer["heat"]),
                            self.need("output")], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        text = r.stdout.decode("utf-8", "replace")
        if r.returncode != 0:
            why = r.stderr.decode("utf-8", "replace").strip().splitlines()
            raise Failure(why[-1] if why else "the output of this run cannot be read")
        if not text.startswith("fluxes\n"):
            heat_gradient(json.loads(text), res)
            return
        lines = text.splitlines(True)[1:]
        res["notes"] += [l[5:].strip() for l in lines if l.startswith("note ")]
        with open(os.path.join(self.work, "fluxes.txt"), "w") as h:
            h.writelines(l for l in lines if not l.startswith("note "))
        viscosity(a, self, res, "ps", "W/(m K)", heat=True)

    def do_energy(self, a, res):
        """The code's script gives the table in ECCE's units: "units", "production",
        "term NAME KIND" and "row TIME VALUE..." lines."""
        if "energies" not in self.offer:
            raise Failure("%s run gives no energies against time" % self.title)
        r = subprocess.run([sys.executable, os.path.join(self.folder, self.offer["energies"]),
                            self.need("output")], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if r.returncode != 0:
            why = r.stderr.decode("utf-8", "replace").strip().splitlines()
            raise Failure(why[-1] if why else "the output of this run cannot be read")
        names, kinds, rows, start = [], [], [], []
        for w in (l.split() for l in r.stdout.decode("utf-8", "replace").splitlines()):
            if w[:2] == ["units", "lj"]:
                self.reduce()
            elif w[:1] == ["production"]:
                start.append(float(w[1]))
            elif w[:1] == ["term"] and len(w) == 3:
                names.append(w[1])
                kinds.append(w[2])
            elif w[:1] == ["row"] and len(w) == len(names) + 2:
                rows.append([float(x) for x in w[1:]])
        if not rows:
            raise Failure("the output of this run has no table of energies against time")
        reduced = self.length != "nm"
        units = [(self.REDUCED.get(k, "ε") if reduced else self.UNITS.get(k, pretty_unit("kJ/mol")))
                 for k in kinds]
        self.production = lambda: start[0] if start else None
        self.energy_result(a, res, names, units, rows)
        if reduced and a.terms:
            res["notes"].append("Reduced Lennard-Jones units; energies are per atom.")

    def selection(self, a, res, extra):
        """For the analyses GROMACS runs have too (rms, rmsf, gyrate, hbond): the
        trajectory and the atoms, their molecules and bonds in extra as topology()
        gives them. They follow atoms in nm and ps."""
        atoms = self.atoms()
        if self.length != "nm":
            raise Failure("%s needs a run in real units, not reduced Lennard-Jones units; "
                          "for a bead model use the chain size" % a.analysis)
        extra.update(molecule=[at[7] for at in atoms], bonds=self.bonds, pbc="xyz")
        self.from_production(a, res)
        return {"traj.xtc": self.trajectory()}, atoms

    def do_rms(self, a, res):
        if a.against == "calc":
            raise Failure("--against calc compares GROMACS runs; choose start, frame or average")
        do_rms(a, self.calc, self, res)

    def do_rmsf(self, a, res):
        do_rmsf(a, self.calc, self, res)

    def do_gyrate(self, a, res):
        do_gyrate(a, self.calc, self, res)

    def do_hbond(self, a, res):
        do_hbond(a, self.calc, self, res)

    def atoms(self):
        more = ["--bonds"] if self.offer.get("bonds") == "yes" else []
        more += ["--charges"] if self.offer.get("charges") == "yes" else []
        r = subprocess.run([sys.executable, os.path.join(self.folder, self.offer["describe"]),
                            self.need("input")] + more, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if r.returncode != 0:
            why = r.stderr.decode("utf-8", "replace").strip().splitlines()
            raise Failure(why[-1] if why else "the input of this run cannot be read")
        # Bonds and charges are for this script only: mdanalysis refuses lines it does not know.
        lines = r.stdout.decode("utf-8", "replace").splitlines()
        path = os.path.join(self.work, "run.mdsystem")
        with open(path, "w") as h:
            h.write("".join(l + "\n" for l in lines if not l.startswith(("bond ", "charge "))))
        self.system = ["--system", path]
        out, seen, numbers, place, pairs, charge = [], {}, {}, {}, [], {}
        for w in (line.split() for line in lines):
            if w[:1] == ["step"]:
                self.step = float(w[1])
            if w[:2] == ["units", "reduced"]:
                self.reduce()
            elif w[:1] == ["atom"]:
                index = seen[w[5]] = seen.get(w[5], -1) + 1
                mol = numbers.setdefault(w[5], len(numbers) + 1)
                place[w[1]] = len(out)
                out.append((w[6], w[6], w[2], w[3], float(w[4]), index, 0, mol, 1))
            elif w[:1] == ["bond"] and len(w) == 3:
                pairs.append((w[1], w[2]))
            elif w[:1] == ["charge"] and len(w) == 3:
                charge[w[1]] = float(w[2])
        self.bonds = [(place[i], place[j]) for i, j in pairs if i in place and j in place]
        # All or nothing: an ion with some charges missing would get a wrong sum.
        self.q = None
        if place and all(i in charge for i in place):
            self.q = [0.0] * len(out)
            for i, k in place.items():
                self.q[k] = charge[i]
        return out

    def charges(self):
        if not hasattr(self, "q"):
            self.atoms()
        return self.q


def stored_steps(calc, name):
    """The numbers of each step of a stored property; [] without it."""
    path = os.path.join(calc, "Props", name)
    if not os.path.isfile(path):
        return []
    with open(path, errors="replace") as h:
        return [[float(x) for x in t.split()]
                for t in re.findall(r"<step number[^>]*>([^<]*)</step>", h.read())]


class StoredFrames(EcceMd):
    """The frames ECCE drew from the output of any run (GEOMTRACE, LATTICEVEC,
    FRAMETIME), where the trajectory file itself is not with the calculation."""

    title = "a stored"
    analyses = ("rdf", "density")

    def __init__(self, calc, missing):
        EcceMd.__init__(self, calc)
        self.missing, self.path = missing, None
        self.frames, self.boxes = stored_steps(calc, "GEOMTRACE"), stored_steps(calc, "LATTICEVEC")
        n = len(self.frames)
        if len(self.boxes) == 1:            # a box that stays is stored once
            self.boxes *= n
        times = [t[0] for t in stored_steps(calc, "FRAMETIME") if t]
        self.timed = len(times) == n
        self.times = times if self.timed else list(range(n))
        self.usable = (n > 1 and len(self.boxes) == n and all(len(b) == 9 for b in self.boxes) and
                       all(len(f) == len(self.frames[0]) for f in self.frames))

    def production(self):
        if not self.timed:
            return None
        path = os.path.join(self.calc, "Props", "MDPRODSTART")
        if os.path.isfile(path):
            with open(path, errors="replace") as h:
                found = re.search(r"<value[^>]*>([^<]+)</value>", h.read())
            if found:
                return float(found.group(1))
        return EcceMd.production(self)

    def atoms(self):
        """Elements from the frames, molecules from the bonds of the structure."""
        with open(os.path.join(self.calc, "Props", "GEOMTRACE"), errors="replace") as h:
            found = re.search(r'rowLabels="([^"]*)"', h.read())
        elements = [re.sub(r"^\d+-|\d+$", "", w) for w in (found.group(1).split() if found else ())]
        n = len(self.frames[0]) // 3
        if len(elements) != n:
            raise Failure("the stored frames do not say what their atoms are")
        first = list(range(n))              # of each atom's molecule

        def root(i):
            while first[i] != i:
                i = first[i]
            return i
        path = os.path.join(self.calc, "Parameters", "chemsys.mvm")
        text = open(path, errors="replace").read() if os.path.isfile(path) else ""
        count = re.search(r"^num_atoms:\s*(\d+)", text, re.M)
        if count and int(count.group(1)) == n and "\nbond_list:" in text:
            for line in text.split("\nbond_list:", 1)[1].splitlines()[1:]:
                w = line.split()
                if len(w) < 3 or not (w[0].isdigit() and w[1].isdigit()):
                    break
                i, j = root(int(w[0]) - 1), root(int(w[1]) - 1)
                first[max(i, j)] = min(i, j)
        members = {}
        for i in range(n):
            members.setdefault(root(i), []).append(i)
        masses, out = dict(MASSES), [None] * n
        for mol, atoms in enumerate(members.values()):
            kinds = [elements[i] for i in atoms]
            name = "".join(e + (str(kinds.count(e)) if kinds.count(e) > 1 else "")
                           for e in sorted(set(kinds)))
            for k, i in enumerate(atoms):
                out[i] = (name, name, elements[i], elements[i], masses.get(elements[i], 0.0),
                          k, 0, mol + 1, 1)
        return out

    def do_density(self, a, res):
        if a.dens == "mass":
            unknown = sorted(set(at[3] for at in self.atoms() if not at[4]))
            if unknown:
                raise Failure("no mass is known for %s; choose the number density" % ", ".join(unknown))
        EcceMd.do_density(self, a, res)

    def trajectory(self):
        """The frames as a .gro file: Angstrom to nm, the box as v1x v2y v3z and the rest."""
        if not self.path:
            self.path = os.path.join(self.work, "stored.gro")
            with open(self.path, "w") as h:
                for x, b, t in zip(self.frames, self.boxes, self.times):
                    h.write("stored, t= %.6f\n%d\n" % (t, len(x) // 3))
                    for i in range(0, len(x), 3):
                        h.write("%20s%12.6f%12.6f%12.6f\n" % ("", x[i] / 10, x[i + 1] / 10, x[i + 2] / 10))
                    h.write(" ".join("%.6f" % (b[k] / 10) for k in (0, 4, 8, 1, 2, 3, 5, 6, 7)) + "\n")
        return self.path

    def said(self):
        return ("From the %d stored frames: the trajectory file, %s, is not with this calculation."
                % (len(self.frames), self.missing))

    def do_groups(self, a, res):
        EcceMd.do_groups(self, a, res)
        res["notes"].append(self.said())

    def frames_note(self, said, res):
        res["notes"].append(self.said())
        if self.timed:
            EcceMd.frames_note(self, said, res)
        else:
            res["notes"].append("%s frames were used; their times are not known." % said["frames"][0])


def without_trajectory(calc, run):
    """The stored frames for a run whose trajectory is not here; None if it is.
    A run with neither says so, and what to do."""
    if isinstance(run, Described):
        missing, here = run.offer["trajectory"], "trajectory" in run.files and "input" in run.files
    elif run:
        missing, here = "eccemd.gro", "eccemd.gro" in run.files and "eccemd.mdin" in run.files
    else:
        missing, here = "traj.xtc", find_file(calc, "traj.xtc")
    if here:
        return None
    frames = StoredFrames(calc, missing)
    # A slab's empty direction would count as liquid.
    if frames.usable and run_pbc(calc) == "xyz":
        return frames
    if find_file(calc, missing) or (not run and (find_file(calc, "ecce_pp.top") or
                                                 find_file(calc, "topol.tpr"))):
        return None                         # the analysis itself says what is missing
    why = why_missing(calc, missing)
    energies = find_file(calc, "ener.edr") if not run else "eccemd.mdout" in run.files
    if energies:
        why = "Only the energies can be analysed: " + why
    elif "larger than" not in why and "was set to" not in why:
        why = ("There is nothing to analyse: the trajectory, %s, is not stored with this calculation, "
               "and neither are two or more frames with their periodic box. Bring the file "
               "from the run directory with ecce-fetch, or run the calculation again as "
               "molecular dynamics with a trajectory." % missing)
    raise Failure(why)


class GromacsRun(EcceMd):
    """The .xtc of a GROMACS run, for the analyses all codes share."""

    title = "a GROMACS"

    def __init__(self, gmx, xtc, atoms, extra=None):
        self.work, self.commands = gmx.work, gmx.commands
        self.program_notes = gmx.program_notes
        self.xtc, self.known, self.extra = xtc, atoms, extra or {}

    def charges(self):
        return self.extra.get("charges")

    def molecules(self):
        return self.extra.get("molecule") or [at[7] for at in self.known]

    def trajectory(self):
        return self.xtc

    def production(self):
        return None                         # equilibrated in runs of their own

    def atoms(self):
        return self.known


def described(calc):
    """The run in this folder as its code describes it; None for GROMACS."""
    here = os.path.dirname(os.path.realpath(__file__))
    dirs = [os.path.join(here, "parsers"), os.path.join(here, "..", "scripts", "parsers")]
    if os.environ.get("ECCE_HOME"):
        dirs.insert(0, os.path.join(os.environ["ECCE_HOME"], "scripts", "parsers"))
    dirs = pack_parsers() + dirs            # a code from a pack has its own folder
    for d in dirs:
        for n in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if n.endswith(".mdsystem"):
                with open(os.path.join(d, n)) as h:
                    offer = dict(l.split(None, 1) for l in h.read().splitlines()
                                 if l.strip() and l[0] != "#")
                if "describe" not in offer:     # EcceMd reads its own files
                    continue
                run = Described(calc, offer, d)
                if run.files:
                    return run
    return None


def statistics(time, v):
    n = len(v)
    mean, t0 = sum(v) / n, sum(time) / n
    var = sum((t - t0) ** 2 for t in time)
    slope = sum((t - t0) * (x - mean) for t, x in zip(time, v)) / var if var > 0 else 0
    error = None
    if n >= 10:
        means = [sum(b) / len(b) for b in (v[k * n // 5:(k + 1) * n // 5] for k in range(5))]
        error = math.sqrt(sum((m - sum(means) / 5) ** 2 for m in means) / 4 / 5)
    return {"average": mean, "error estimate": error,
            "rmsd": math.sqrt(sum((x - mean) ** 2 for x in v) / n),
            "drift": slope * (time[-1] - time[0])}


# --- output -------------------------------------------------------------------

def fmt(v):
    if v is None:
        return "-"
    if isinstance(v, float):
        return "%.6g" % v
    return str(v)


def text_report(res):
    out = io.StringIO()
    out.write("%s of %s\n" % (res["analysis"], res["calc"]))
    if res["analysis"] == "groups":
        g = res["groups"]
        out.write("%d atoms\n" % g["atoms"])
        for k in ("molecules", "residues", "elements", "atomnames"):
            out.write("%s: %s\n" % (k, ", ".join("%s (%d)" % (e["name"], e["atoms"])
                                                  for e in g[k])))
        for o in res.get("offers", ()):
            out.write("also for this run: %s (%s)\n" % (o["key"], o["label"]))
    if res["analysis"] == "energy" and "series" not in res:
        out.write("terms: %s\n" % ", ".join(res["terms"]))
    if res["analysis"] == "energy" and res.get("averages_from"):
        out.write("Averages from %g %s\n" % (res["averages_from"], res["x"]["unit"]))
    for s in res.get("summary", []):
        if "value" in s:
            out.write("%s: %s %s\n" % (s["name"], fmt(s["value"]), s["unit"]))
        else:
            out.write("%s: average %s, error estimate %s, RMSD %s, drift %s %s\n"
                      % (s["name"], fmt(s["average"]), fmt(s["error estimate"]),
                         fmt(s["rmsd"]), fmt(s["drift"]), s["unit"]))
    if "table" in res and res["table"]["rows"]:
        t = res["table"]
        rows = [[heading(c) for c in t["columns"]]] + [[fmt(v) for v in r] for r in t["rows"]]
        wide = [max(len(r[k]) for r in rows) for k in range(len(rows[0]))]
        for r in rows:
            out.write("  ".join(v.ljust(n) for v, n in zip(r, wide)).rstrip() + "\n")
    for n in res.get("notes", []):
        out.write("note: %s\n" % n)
    return out.getvalue()


def heading(c):
    return "%s (%s)" % (c["name"], c["unit"]) if c["unit"] else c["name"]


def curve_columns(res):
    return [[heading(c)] + c["values"] for c in [res["x"]] + res["series"]]


def csv_report(res):
    out = io.StringIO()
    w = csv.writer(out, lineterminator="\n")
    if "x" not in res:
        return text_report(res)
    if "table" in res:
        # Blocks of unequal length side by side, each with its own columns.
        blocks = [curve_columns(res)]
        if "correlation" in res:
            blocks.append(curve_columns(res["correlation"]))
        t = res["table"]
        blocks.append([[heading(c)] + [r[k] for r in t["rows"]]
                       for k, c in enumerate(t["columns"])])
        cols = [c for b in blocks for c in b]
        for i in range(max(len(c) for c in cols)):
            w.writerow([fmt(c[i]) if i < len(c) else "" for c in cols])
        return out.getvalue()
    head = ["%s (%s)" % (res["x"]["name"], res["x"]["unit"]) if res["x"]["unit"]
            else res["x"]["name"]]
    head += ["%s (%s)" % (s["name"], s["unit"]) if s["unit"] else s["name"]
             for s in res["series"]]
    labels = res["x"].get("labels")
    if labels:
        head.insert(1, res["x"]["label name"])
    w.writerow(head)
    for i, x in enumerate(res["x"]["values"]):
        w.writerow([fmt(x)] + ([labels[i]] if labels else []) + [fmt(s["values"][i]) if i < len(s["values"]) else ""
                               for s in res["series"]])
    return out.getvalue()


def _finite(v):
    """NaN and infinity become null: they are not JSON."""
    if isinstance(v, float) and not math.isfinite(v):
        return None
    if isinstance(v, dict):
        return dict((k, _finite(x)) for k, x in v.items())
    if isinstance(v, list):
        return [_finite(x) for x in v]
    return v


def main(argv=None):
    ap = argparse.ArgumentParser(prog="ecce-gmxanalysis", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("calc", help="the calculation folder (or file:// URL)")
    ap.add_argument("analysis", choices=ANALYSES + tuple(pack_analyses()))
    ap.add_argument("--ref", help="rdf: reference group; hbond: first group")
    ap.add_argument("--sel", help="rdf: the group counted around --ref, atoms of the same "
                    "molecule included, as gmx rdf does unless given -excl; hbond: second group")
    ap.add_argument("--group", help="rms, rmsf, gyrate, density, chains: the group")
    ap.add_argument("--fit", help="rms, rmsf: the group to fit on (default --group)")
    ap.add_argument("--against", choices=("start", "frame", "average", "calc"), default="start",
                    help="rms: the reference: the start (default), a frame of the run "
                    "(--refframe), the average structure, or the starting structure of "
                    "another calculation with the same atoms (--refcalc)")
    ap.add_argument("--refframe", type=float, help="rms --against frame: its time in ps")
    ap.add_argument("--refcalc", help="rms --against calc: the other calculation's folder")
    ap.add_argument("--per", choices=("atom", "residue"), default="atom",
                    help="rmsf: a value per atom (default) or per residue")
    ap.add_argument("--terms", help="energy: comma-separated term names")
    ap.add_argument("--rmax", type=float, default=0.0,
                    help="rdf: largest r in nm (default: half the box)")
    ap.add_argument("--cutoff", type=float, default=0,
                    help="residence: shell radius in nm (default: the first minimum of g(r))")
    ap.add_argument("--temperature", type=float,
                    help="conductivity: the temperature of the run in K")
    ap.add_argument("--charge-ref", type=float, default=None,
                    help="conductivity: charge of the --ref ions in e (default: the sum over the "
                         "atoms of an ion in the topology, rounded; +1 if the run does not tell)")
    ap.add_argument("--charge-sel", type=float, default=None,
                    help="conductivity: charge of the --sel ions in e (default: from the topology; -1 if the run does not tell)")
    ap.add_argument("--plateau", help="viscosity: read the running integral between these two times, "
                    "e.g. 5,10 in ps (default: chosen from the correlation time)")
    ap.add_argument("--tstar", type=float, default=0,
                    help="residence: an absence of up to this many ps does not end a stay (default 0)")
    ap.add_argument("--bin", type=float, default=0.002, help="rdf: bin width in nm")
    ap.add_argument("--surf", choices=("mol", "res"),
                    help="rdf: distances from the surface of each molecule/residue of --ref")
    ap.add_argument("--axis", default="z", choices=("x", "y", "z"), help="density: the axis")
    ap.add_argument("--slices", type=int, default=50, help="density: number of slices")
    ap.add_argument("--dens", default="number", choices=("number", "mass", "charge"),
                    help="density: what is counted")
    ap.add_argument("--donors", default="N O", help="hbond: donor elements (default \"N O\")")
    ap.add_argument("--acceptors", default="N O",
                    help="hbond: acceptor elements (default \"N O\")")
    ap.add_argument("--distance", type=float, default=0.35,
                    help="hbond: largest donor-acceptor distance in nm (default 0.35)")
    ap.add_argument("--angle", type=float, default=30.0,
                    help="hbond: largest hydrogen-donor-acceptor angle in degrees (default 30)")
    ap.add_argument("--pairs", type=int, default=100,
                    help="hbond: rows of the donor-acceptor table (default 100)")
    ap.add_argument("--begin", type=float, help="first time to use (ps)")
    ap.add_argument("--end", type=float, help="last time to use (ps)")
    ap.add_argument("--gmx", help="the gmx program")
    ap.add_argument("--threads", type=int, default=4, help="OpenMP threads for gmx (default 4)")
    ap.add_argument("--keep", action="store_true", help="keep the scratch directory")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--csv", action="store_true")
    a = ap.parse_args(argv)

    res = {"analysis": a.analysis, "calc": a.calc, "notes": []}
    work = None
    try:
        calc = calc_dir(a.calc)
        res["calc"] = calc
        gmx = EcceMd(calc)
        if not gmx.files:
            gmx = described(calc)
        if a.analysis in ("groups",) + StoredFrames.analyses:
            #  Also beside an error: the panel greys what needs gmx by it.
            missing = needs_gmx(calc, a.gmx) if a.analysis == "groups" and not gmx else {}
            if missing:
                res["needs_gmx"] = missing
            stored = without_trajectory(calc, gmx)
            if stored:
                res.pop("needs_gmx", None)      # the stored frames need no gmx
            gmx = stored or gmx
        if gmx:
            run = getattr(gmx, "do_" + a.analysis, None)
            if a.analysis not in ("groups",) + tuple(gmx.analyses):
                raise Failure("%s is not available for %s run (%s are)"
                              % (a.analysis, gmx.title, " and ".join(gmx.analyses)))
            gmx.work = work = tempfile.mkdtemp(prefix="ecce-gmxanalysis-")
            run(a, res)
        elif a.analysis not in ANALYSES:
            work = tempfile.mkdtemp(prefix="ecce-gmxanalysis-")
            gmx = Scratch(a, work)
            do_pack(a, calc, gmx, res)
        else:
            work = tempfile.mkdtemp(prefix="ecce-gmxanalysis-")
            if a.analysis == "groups":
                res["offers"] = offers(a, calc, work)
            gmx = Gmx(a.gmx, work, a.threads)
            globals()["do_" + a.analysis](a, calc, gmx, res)
            if gmx.exe:
                res["gmx"] = gmx.exe
        res["commands"] = [" ".join(c) for c in gmx.commands]
        res["notes"] += gmx.program_notes
    except Failure as e:
        res["error"] = str(e)
    finally:
        if work and not a.keep:
            shutil.rmtree(work, ignore_errors=True)
        elif work:
            res["notes"].append("scratch directory kept: %s" % work)
    if a.json:
        sys.stdout.write(json.dumps(_finite(res), ensure_ascii=False) + "\n")
    elif "error" in res:
        pass
    elif a.csv:
        sys.stdout.write(csv_report(res))
    else:
        sys.stdout.write(text_report(res))
    if "error" in res:
        sys.stderr.write("ecce-gmxanalysis: %s\n" % res["error"])
        return 2
    return 0


if __name__ == "__main__":
    try:
        sys.stdout.reconfigure(encoding="utf-8")
    except Exception:
        pass
    sys.exit(main())
