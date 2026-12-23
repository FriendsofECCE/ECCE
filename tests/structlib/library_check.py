#!/usr/bin/env python3
"""Sanity check of every Structure Library entry (no build needed).

    tests/structlib/library_check.py [library-dir]

Per .mvm: readable, atoms not closer than 0.6 A, bonded pairs within a factor
of the covalent-radius sum, no isolated atom unless the file has no bonds at
all, and the formula (in the file name or in FORMULA) matches the atoms.  Every atom must have
its neutral valence or belong to a named charged group (charged_group); a
structure with a net charge or an open valence must stand in CHARGED or
OPEN_SHELL with the reason.  A multiple bond must also look like one: not
longer than a single bond, both ends flat.  Polymers (Fibres), ligands with
open donor sites, diatomics and polyoxometalates are exempt from the valence
rule; Nub pseudo-atoms are skipped.  Exit 1 on failure.
"""
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LIB = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
    ROOT, "data", "client", "StructureLibrary")

# Covalent radii (Cordero 2008), A
RAD = {"H": .31, "He": .28, "B": .84, "C": .76, "N": .71, "O": .66, "F": .57,
       "Na": 1.66, "Al": 1.21, "Si": 1.11, "P": 1.07, "S": 1.05, "Cl": 1.02,
       "Ti": 1.60, "V": 1.53, "Cr": 1.39, "Fe": 1.32, "Zn": 1.22, "Ga": 1.22,
       "Se": 1.20, "Br": 1.20, "Nb": 1.64, "Mo": 1.54, "Sn": 1.39, "Te": 1.38,
       "I": 1.39, "Ta": 1.70, "W": 1.62}
# neutral valences (sum of bond orders)
VALENCE = {"H": (1,), "B": (3,), "C": (4,), "N": (3,), "O": (2,), "F": (1,),
           "Al": (3,), "Si": (4,), "P": (3, 5), "S": (2, 4, 6), "Cl": (1,),
           "Se": (2, 4, 6), "Br": (1,), "Sn": (2, 4), "Te": (2, 4, 6), "I": (1,)}
# longest double bond accepted, A: beyond it the atom lacks a hydrogen instead
LONGEST = {"CC": 1.50, "CN": 1.45, "CO": 1.36, "NN": 1.40, "NO": 1.35, "CS": 1.80,
           "OS": 1.60, "OP": 1.65}
# entries with charged groups (nitro excepted) -> (net charge, why)
CHARGED = {
    "Natural_products_and_drugs/Vitamins/Thiamine.mvm": (1, "thiazolium cation"),
}


def ions(folder, names, charge, why):
    for name in names.split():
        CHARGED["Biomolecules/%s/%s.mvm" % (folder, name)] = (charge, why)


# standard molecular formulas: a wrong hydrogen count or a missing
# group leaves every valence satisfied, so only the formula shows it
FORMULA = dict(x.split(":") for x in """
5_Methylcytosine:C5H7N3O Adenine:C5H5N5 ADP:C10H15N5O10P2 AMP:C10H14N5O7P ATP:C10H16N5O13P3
CMP:C9H14N3O8P cyclic_AMP:C10H12N5O6P cyclic_GMP:C10H12N5O7P Cytosine:C4H5N3O
deoxy_AMP:C10H14N5O6P deoxy_CMP:C9H14N3O7P deoxy_GMP:C10H14N5O7P GMP:C10H14N5O8P Guanine:C5H5N5O
Thymine:C5H6N2O2 TMP:C10H15N2O8P UMP:C9H13N2O9P Uracil:C4H4N2O2 Aludrine:C11H17NO3
Arecoline:C8H13NO2 Atropine:C17H23NO3 Benzadrine:C9H13N Benzedrex:C10H21N
beta_Phenylethylamine:C8H11N Caffeine:C8H10N4O2 Coniine:C8H17N Ephedrine:C10H15NO
Guvacine:C6H9NO2 Hordenine:C10H15NO Mescaline:C11H17NO3 Morphine:C17H19NO3 Nicotine:C10H14N2
N_Methylpyrrolidine:C5H11N Piperine:C17H19NO3 Synephrin:C9H13NO2 Theobromine:C7H8N4O2
Theophylline:C7H8N4O2 Tyramine:C8H11NO 7_ACA:C10H12N2O5S 7_ADCA:C8H10N2O3S
Cefazolin:C14H14N8O4S3 Cephalexin:C16H17N3O4S Cephalosporin_C:C16H21N3O8S
Cephamandole:C18H18N6O5S2 Chloramphenicol:C11H12Cl2N2O5 6_APA:C8H12N2O3S Amoxycillin:C16H19N3O5S
Ampicillin:C16H19N3O4S Penicillin_G:C16H18N2O4S Penicillin_V:C16H18N2O5S Aureomycin:C22H23ClN2O8
Terracyclin:C22H24N2O9 Tetracycline:C22H24N2O8 5_beta_Androstane:C19H32
5_beta_Cholestan_3a_ol:C27H48O 5_beta_Cholestane_3a_ol:C27H48O 5_beta_Cholestane:C27H48
5_beta_Sterane:C17H28 Cholesterol:C27H46O Epinephrine:C9H13NO3 Norepinephrine:C8H11NO3
Stilbestrol:C18H20O2 Testosterone:C19H28O2 Thyroxine:C15H11I4NO4 Triiodothyronine:C15H12I3NO4
a_D_Glucopyranose:C6H12O6 a_D_Xylofuranose:C5H10O5 beta_D_Allopyranose:C6H12O6
beta_D_Altropyranose:C6H12O6 beta_D_Arabinofuranose:C5H10O5 beta_D_Galactopyranose:C6H12O6
beta_D_Glucofuranose:C6H12O6 beta_D_Glucopyranose:C6H12O6 beta_D_Gulopyranose:C6H12O6
beta_D_Idopyranose:C6H12O6 beta_D_Lyxofuranose:C5H10O5 beta_D_Mannopyranose:C6H12O6
beta_D_Ribofuranose:C5H10O5 beta_D_Talopyranose:C6H12O6 D_Erythrose:C4H8O4
D_Glyerinaldehyde:C3H6O3 D_Threose:C4H8O4 Lactose:C12H22O11 Maltose:C12H22O11 Sucrose:C12H22O11
a_D_Fructofuranose:C6H12O6 a_D_Fructopyranose:C6H12O6 a_D_Psicofuranose:C6H12O6
a_D_Psicopyranose:C6H12O6 a_D_Sorbopyranose:C6H12O6 a_D_Tagatofuranose:C6H12O6
a_D_Tagatopyranose:C6H12O6 a_Tocopherol:C29H50O2 L_Ascorbic_Acid:C6H8O6 Menadione:C11H8O2
Niacinamide:C6H6N2O Niacin:C6H5NO2 Pyridoxal:C8H9NO3 Pyridoxamine:C8H12N2O2 Pyridoxine:C8H11NO3
Thiamine:C12H17N4OS Tocopherol_basic_structure:C13H18O2 Vitamin_A1:C20H30O Vitamin_A2:C20H28O
Vitamin_B2:C17H20N4O6 Vitamin_D2:C28H44O Vitamin_D3:C27H44O Vitamin_K1:C31H46O2
Vitamin_K2:C41H56O2 Acetic_Acid:C2H4O2 Acetone:C3H6O Acetonitrile:C2H3N
Acetylsalicylic_Acid:C9H8O4 Dichloroacetic_Acid:C2H2Cl2O2 Diethylether:C4H10O
Dimethylsulfoxide:C2H6OS D_Tartaric_Acid:C4H6O6 Ethanol:C2H6O Ethylacetate:C4H8O2
Formaldehyde:CH2O Formic_Acid:CH2O2 Fumaric_Acid:C4H4O4 L_Malic_Acid:C4H6O5 Maleic_Acid:C4H4O4
Methanol:CH4O n_Butyric_Acid:C4H8O2 Oxalic_Acid:C2H2O4 Adamantane:C10H16 cis_Decaline:C10H18
Cyclobutane:C4H8 Cyclohexane_boat:C6H12 Cyclohexane_chair:C6H12 Cyclohexene:C6H10
Cyclooctane:C8H16 Cyclopentadiene:C5H6 Cyclopentane:C5H10 Cyclopentene:C5H8 Cyclopropane:C3H6
Cyclopropene:C3H4 trans_Decaline:C10H18 Twistane:C10H16 Acetanilide:C8H9NO
Acetophenetidine:C10H13NO2 a_Naphthylamine:C10H9N Aniline:C6H7N Diphenylamine:C12H11N
N_Me_N_Phenyl_b_naphthylamine:C17H15N N_Methylaniline:C7H9N N_N_Dimethylaniline:C8H11N
1_Hydroxyanthraquinone:C14H8O3 2_4_Dichlorophenol:C6H4Cl2O 3_Phenylpropene:C9H10 Anisole:C7H8O
Anthracene:C14H10 Benzene:C6H6 Benzoic_Acid:C7H6O2 beta_Naphthol:C10H8O Ethylbenzene:C8H10
Isophthalic_Acid:C8H6O4 m_Xylene:C8H10 Nitrobenzene:C6H5NO2 o_Xylene:C8H10 p_Benzoquinone:C6H4O2
Phenanthrene:C14H10 Phenol:C6H6O Phenylacetylene:C8H6 Phenylethylene:C8H8 Phthalic_Acid:C8H6O4
p_Xylene:C8H10 Terephthalic_Acid:C8H6O4 Toluene:C7H8 3_Pyrroline:C4H7N Benzimidazole:C7H6N2
Benzoxazole:C7H5NO Carbazole:C12H9N Furan:C4H4O Imidazole:C3H4N2 Indole:C8H7N Isoquinoline:C9H7N
Oxazole:C3H3NO Piperidine:C5H11N Purine:C5H4N4 Pyrazine:C4H4N2 Pyrazole:C3H4N2 Pyridazine:C4H4N2
Pyridine:C5H5N Pyrimidine:C4H4N2 Pyrrole:C4H5N Pyrrolidine:C4H9N Quinoline:C9H7N
Tetrahydropyran:C5H10O Thiazole:C3H3NS Thiophene:C4H4S Butadiene:C4H6 Ethane:C2H6 Ethene:C2H4
Ethyne:C2H2 Isobutane:C4H10 Isobutene:C4H8 Isoprene:C5H10 Methane:CH4 Methylallene:C4H6
Propane:C3H8 Propene:C3H6
""".split())

AA = "Amino_acids/"
NEUTRAL = ("Alanine Asparagine Cysteine Cysteine-X Glutamine Glycine Histidine-D "
           "Histidine-E Isoleucine Leucine Methionine Phenylalanine Proline Serine "
           "Threonine Tryptophan Tyrosine Valine")
ions(AA + "N_Terminus", NEUTRAL, 1, "N-terminal ammonium")
ions(AA + "N_Terminus", "Arginine Histidine-P Lysine", 2, "N-terminal ammonium, cationic side chain")
ions(AA + "N_Terminus", "Aspartate Glutamate", 0, "N-terminal ammonium, side-chain carboxylate")
ions(AA + "C_Terminus", NEUTRAL, -1, "C-terminal carboxylate")
ions(AA + "C_Terminus", "Arginine Histidine-P Lysine", 0, "C-terminal carboxylate, cationic side chain")
ions(AA + "C_Terminus", "Aspartate Glutamate", -2, "C-terminal and side-chain carboxylate")
ions(AA + "Interior", "Arginine Histidine-P Lysine", 1, "cationic side chain")
ions(AA + "Interior", "Aspartate Glutamate", -1, "side-chain carboxylate")
for part in ("3_Terminus", "Interior"):
    ions("DNA/Chain_units/" + part, "Deoxyadenosine Deoxycytidine Deoxyguanosine Deoxythymidine",
         -1, "phosphodiester of the chain")
    ions("RNA/Chain_units/" + part, "Adenosine Cytidine Guanosine Uridine",
         -1, "phosphodiester of the chain")
ions("DNA/Base_pairs", "A_5-T_3 C_5-G_3 G_5-C_3 T_5-A_3", -1, "phosphodiester of one strand")
ions("DNA/Base_pairs", "A-T C-G", -2, "phosphodiester of both strands")
# entries with unpaired electrons -> (atoms with an open valence, why); none now
OPEN_SHELL = {}
EXEMPT_VALENCE = ("Polyoxometalates", "Fibres", "Ligands", "Diatomics")
# entries meant to hold an unbonded atom (ion in a crown ether)
UNBONDED_OK = ("Na-18-crown-6",)


def read(path):
    lines = open(path, errors="replace").read().splitlines()
    txt = "\n".join(lines)
    n = int(re.search(r"^num_atoms:\s*(\d+)", txt, re.M).group(1))
    nb = re.search(r"^num_bonds:\s*(\d+)", txt, re.M)
    nb = int(nb.group(1)) if nb else 0
    i = [l.strip() for l in lines].index("atom_list:") + 1
    atoms = []
    for l in lines[i:i + n]:
        f = l.split()
        e = re.sub(r"[^A-Za-z].*", "", f[0])
        atoms.append((e[:1].upper() + e[1:].lower(), tuple(map(float, f[1:4]))))
    bonds = []
    if nb:
        j = [l.strip() for l in lines].index("bond_list:") + 1
        for l in lines[j:j + nb]:
            f = l.split()
            bonds.append((int(f[0]) - 1, int(f[1]) - 1, float(f[2]) if len(f) > 2 else 1.0))
    return atoms, bonds


def formula_of(atoms):
    c = {}
    for s, _ in atoms:
        if s != "Nub":
            c[s] = c.get(s, 0) + 1
    return c


def name_formula(name):
    """Element counts if the whole name is a formula like C2H6O or H2O, else None."""
    if not re.fullmatch(r"(?:[A-Z][a-z]?\d*)+", name) or not re.search(r"\d", name):
        return None
    c = {}
    for s, k in re.findall(r"([A-Z][a-z]?)(\d*)", name):
        c[s] = c.get(s, 0) + int(k or 1)
    return c


def charged_group(a, sym, nbr, val):
    """(name, formal charge) of the group that explains the valence, or None."""
    s, bonds = sym[a], nbr[a]
    if s == "O" and val[a] == 1 and len(bonds) == 1:
        b = bonds[0][0]
        twin = any(sym[c] in "OS" and o == 2 for c, o in nbr[b])
        if sym[b] == "N" and val[b] == 4:
            return "nitro or N-oxide O", -1
        if sym[b] in "CPS" and twin:
            return {"C": "carboxylate", "P": "phosphate", "S": "sulfonate"}[sym[b]], -1
    if s == "N" and val[a] == 4:
        if len(bonds) == 4:
            return "ammonium", 1
        if any(sym[c] == "O" and val[c] == 1 for c, o in bonds):
            return "nitro or N-oxide N", 1
        if len(bonds) == 3 and any(sym[c] == "C" and o == 2 for c, o in bonds):
            return "iminium", 1
    if s == "O" and val[a] == 3 and len(bonds) == 3:
        return "oxonium", 1
    return None


def electrons(rel, sym, pos, bonds):
    """Problems of the Lewis structure: valences, charges, multiple bonds."""
    err = []
    n = len(sym)
    nbr = [[] for _ in range(n)]
    metal = [False] * n
    for a, b, o in bonds:
        for x, y in ((a, b), (b, a)):
            if sym[y] in VALENCE or sym[y] == "Nub":
                nbr[x].append((y, o))
            else:
                metal[x] = True  # bonded to a metal: donor, its charge unknown
    val = [sum(o for _, o in x) for x in nbr]
    charge, opened, what = 0, 0, []
    for a, s in enumerate(sym):
        if s not in VALENCE or metal[a] or val[a] in VALENCE[s]:
            continue
        g = charged_group(a, sym, nbr, val)
        if g:
            charge += g[1]
            what.append("%s %s%d" % (g[0], s, a + 1))
            continue
        opened += 1
        if rel not in OPEN_SHELL:
            err.append("%s%d valence %g, expected %s" % (
                s, a + 1, val[a], "/".join(map(str, VALENCE[s]))))
    if opened and rel in OPEN_SHELL and opened != OPEN_SHELL[rel][0]:
        err.append("%d atoms with open valence, the list says %d" % (opened, OPEN_SHELL[rel][0]))
    listed = CHARGED.get(rel, (0, None))
    ionic = [w for w in what if not w.startswith("nitro")]
    if not any(metal) and (charge != listed[0] or bool(ionic) != (rel in CHARGED)):
        err.append("net charge %+d, the list says %+d (%s)" % (
            charge, listed[0], ", ".join(ionic) or "no ion"))
    for a, b, o in bonds:
        if o < 2 or metal[a] or metal[b]:
            continue
        k = "".join(sorted(sym[a] + sym[b]))
        if math.dist(pos[a], pos[b]) > LONGEST.get(k, 9):
            err.append("%s%d=%s%d is %.2f A: a single bond" % (
                sym[a], a + 1, sym[b], b + 1, math.dist(pos[a], pos[b])))
        for x in (a, b):
            if sym[x] == "C" and len(nbr[x]) == 3 and height(x, nbr, pos) > 0.25:
                err.append("C%d has a double bond but is pyramidal" % (x + 1))
            if sym[x] == "C" and len(nbr[x]) == 2 and height(x, nbr, pos) > 0.35:
                err.append("C%d is bent: a hydrogen is missing" % (x + 1))
    return sorted(set(err))


def height(x, nbr, pos):
    """Distance of an atom from the plane (line) of its neighbours, A."""
    p = [pos[b] for b, _ in nbr[x]]
    v = [[q[i] - p[0][i] for i in range(3)] for q in p[1:] + [pos[x]]]
    cross = lambda a, b: [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                          a[0] * b[1] - a[1] * b[0]]
    norm = lambda a: math.sqrt(sum(t * t for t in a)) or 1e-9
    if len(p) == 2:
        return norm(cross(v[0], v[1])) / norm(v[0])
    c = cross(v[0], v[1])
    return abs(sum(s * t for s, t in zip(c, v[2]))) / norm(c)


def check(path):
    rel = os.path.relpath(path, LIB)
    err = []
    try:
        atoms, bonds = read(path)
    except Exception as e:
        return ["unreadable: %s" % e]
    if not atoms:
        return ["no atoms"]
    pos = [p for _, p in atoms]
    sym = [s for s, _ in atoms]
    for s in set(sym) - set(RAD) - {"Nub"}:
        err.append("unknown element %s" % s)
    d = lambda a, b: math.dist(pos[a], pos[b])
    for a in range(len(atoms)):
        for b in range(a + 1, len(atoms)):
            if "Nub" not in (sym[a], sym[b]) and d(a, b) < 0.6:
                err.append("atoms %d %d only %.2f A apart" % (a + 1, b + 1, d(a, b)))
    deg = [0] * len(atoms)
    for a, b, o in bonds:
        if not (0 <= a < len(atoms) and 0 <= b < len(atoms)) or a == b:
            err.append("bad bond %d %d" % (a + 1, b + 1))
            continue
        deg[a] += 1; deg[b] += 1
        if o < 1 and (sym[a] in VALENCE) != (sym[b] in VALENCE):
            continue  # Metal-order bond of a pi ligand
        if "Nub" in (sym[a], sym[b]) or not {sym[a], sym[b]} <= set(RAD):
            continue
        if any(x in rel for x in ("Polyoxometalates",)):
            continue  # metal-oxo lengths: structlib_pom
        r = d(a, b) / (RAD[sym[a]] + RAD[sym[b]])
        if not 0.75 <= r <= 1.3:
            err.append("bond %s%d-%s%d %.2f A is %.2f x the radius sum"
                       % (sym[a], a + 1, sym[b], b + 1, d(a, b), r))
        if o not in (0.5, 1, 1.5, 2, 3, 4) and not 0 < o <= 4:
            err.append("bond order %g" % o)
    if bonds:
        for a in range(len(atoms)):
            if deg[a] == 0 and sym[a] != "Nub" and not any(u in rel for u in UNBONDED_OK):
                err.append("atom %s%d has no bond" % (sym[a], a + 1))
    if not any(x in rel for x in EXEMPT_VALENCE):
        err += electrons(rel, sym, pos, bonds)
    name = os.path.splitext(os.path.basename(path))[0]
    nf = name_formula(FORMULA.get(name, name))
    if nf and set(nf) <= set(RAD) and nf != formula_of(atoms):
        err.append("the formula is %s, file has %s" % (FORMULA.get(name, name), formula_of(atoms)))
    return err


bad = 0
n = 0
for dp, _, fs in sorted(os.walk(LIB)):
    for f in sorted(fs):
        if not f.endswith(".mvm"):
            continue
        n += 1
        errs = check(os.path.join(dp, f))
        for e in errs:
            print("FAIL %s: %s" % (os.path.relpath(os.path.join(dp, f), LIB), e))
        bad += bool(errs)
print("%d files, %d with problems" % (n, bad))
sys.exit(1 if bad else 0)
