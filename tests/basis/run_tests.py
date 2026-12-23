#!/usr/bin/env python3
"""
ECCE basis-set export regression suite.

Runs the real ``scripts/parsers/std2<Code>`` exporters over checked-in
``.gbs`` inputs -- the format ``TGBSConfig::dump()`` produces -- and checks
what each code's writer emits.

Needs nothing but Python 3: no GUI, no ECCE services, no chemistry
codes.

    ./run_tests.py            run everything
    ./run_tests.py -v         show each exporter's full output
    ./run_tests.py --update   regenerate the golden files in expected/

Why this exists
---------------
Nothing exercised these writers, and they decide whether a calculation asks
the code for a basis BY NAME or writes out every exponent and coefficient.
Every bug found in them on 2026-09-23 was silent -- a deck that Gaussian
rejects, or one that quietly uses a different basis than the user chose:

  * the Gaussian writer printed ECCE's own basis name rather than the
    translated one, so "midi!", "dz (dunning)" and "sv (dunning-hay)"
    produced decks Gaussian rejects outright;
  * Gaussian's table mapped 6-31G(3df,3pd) to "...3dp", a fatal syntax
    error, which went unnoticed because the value was never printed;
  * both writers fell back to explicit primitives for EVERY element as
    soon as one element's basis was unmappable.

Exit status is 0 only if every check passed.
"""

import argparse
import ast
import importlib
import difflib
import re
import os
import subprocess
import sys

import python_port_test

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PARSERS = os.path.join(REPO, "scripts", "parsers")
DATA = os.path.join(REPO, "data", "admin", "basissets")
FIXTURES = os.path.join(HERE, "fixtures")
EXPECTED = os.path.join(HERE, "expected")

#  (name, fixture, exporter, [assertions])
#  Each assertion is (description, predicate over the emitted text).
CASES = [
    dict(
        name="ecceqm-explicit-shells",
        fixture="water_same.gbs",
        exporter="std2ECCEQM",
        #  ecce-qm always gets every shell, never a library name, so a basis
        #  edited in ECCE is the one that runs; SP shells become S and P.
        expect=[("labels the set with the library name",
                 lambda t: t.startswith("basis 6-31G*\nbasis_data\n")),
                ("writes the oxygen s shells",
                 lambda t: "shell O S\n  5484.6717 0.0018311\n" in t),
                ("splits SP into S and P",
                 lambda t: "shell O P\n  15.539616 0.0708743\n" in t),
                ("ends the block", lambda t: t.rstrip().endswith("end"))],
    ),
    dict(
        name="ecceqm-ascii-whitespace",
        fixture="water_nbsp.gbs",
        exporter="std2ECCEQM",
        #  The Perl reader matched bytes: a row or shell header joined by a
        #  no-break space, or led by a non-ASCII digit, is not data (#1331).
        expect=[("drops the NBSP-joined row",
                 lambda t: "5484.6717" not in t),
                ("drops the NBSP-separated H shell", lambda t: "shell H" not in t)],
    ),
    dict(
        name="ecceqm-ecp-ch3i",
        fixture="ch3i_def2.gbs",
        exporter="std2ECCEQM",
        #  Without the potential the 28 core electrons of iodine would have
        #  no functions to go into (#1197).
        expect=[("writes the core and its local part",
                 lambda t: "\necp\ncore I 28\npotential local\n  2 19.458609 -21.84204\n" in t),
                ("writes s, p and d after it",
                 lambda t: t.index("potential s") < t.index("potential p") < t.index("potential d")),
                ("gives carbon and hydrogen none", lambda t: t.count("\ncore ") == 1),
                ("closes both blocks", lambda t: t.count("\nend\n") == 2)],
    ),
    dict(
        name="nwchem-ascii-whitespace",
        fixture="water_nbsp.gbs",
        exporter="std2NWChem",
        #  "\u00a0aug-cc-pwCVDZ" is not "aug-cc-pwCV..." to Perl's ASCII \s.
        expect=[("keeps the library names", lambda t: "library" in t)],
    ),
    dict(
        name="g16-single-named",
        fixture="water_same.gbs",
        exporter="std2Gaussian-16",
        #  Every atom shares one mappable basis, so the whole molecule goes
        #  on the route card and no primitives are written at all.
        expect=[("uses the route card", lambda t: "useRouteCard" in t),
                ("emits the TRANSLATED name, not ECCE's",
                 lambda t: "useRouteCard 6-31G*" in t),
                ("writes no primitives", lambda t: " S " not in t)],
    ),
    dict(
        name="orca-single-named",
        fixture="water_same.gbs",
        exporter="std2ORCA",
        expect=[("uses the route card", lambda t: "useRouteCard 6-31G*" in t),
                ("writes no %basis block", lambda t: "%basis" not in t)],
    ),
    dict(
        name="g16-mixed-per-element",
        fixture="water_mixed.gbs",
        exporter="std2Gaussian-16",
        #  O's basis is mappable and H's is not. Before per-element naming
        #  BOTH were written out in full.
        expect=[("no route card", lambda t: "useRouteCard" not in t),
                ("O named", lambda t: "6-31G*" in t),
                ("H explicit", lambda t: "18.73113700" in t)],
    ),
    dict(
        name="g16-mixed-nbsp-decoy",
        fixture="water_mixed_nbsp.gbs",
        exporter="std2Gaussian-16",
        #  water_mixed.gbs plus one H row led by a no-break space: Perl's
        #  byte-wise \s never read it as data, so the deck is the clean one's
        #  (#1331); the golden is a copy of g16-mixed-per-element.txt.
        expect=[("decoy row dropped", lambda t: "9.99" not in t)],
    ),
    dict(
        name="orca-mixed-per-element",
        fixture="water_mixed_orca.gbs",
        exporter="std2ORCA",
        expect=[("no route card", lambda t: "useRouteCard" not in t),
                ("O named via NewGTO",
                 lambda t: 'NewGTO O "6-31G*" end' in t),
                ("H explicit", lambda t: "18.73113700" in t)],
    ),
    dict(
        name="g16-ecp-per-element",
        fixture="pth_ecp.gbs",
        exporter="std2Gaussian-16",
        #  Pt carries an ECP so keeps explicit primitives; H does not and is
        #  still named. Naming is decided per element, not per molecule.
        expect=[("H named", lambda t: "6-31G*" in t),
                ("Pt explicit", lambda t: "2.63000000" in t),
                ("ECP still written", lambda t: "PT-ECP" in t)],
    ),
    dict(
        name="orca-general-contraction",
        fixture="water_gencontr.gbs",
        exporter="std2ORCA",
        #  cc-pVDZ oxygen s is 8 primitives and TWO contractions.  The ORCA
        #  writer once wrote only the first, so water had 23 functions
        #  instead of 24 and the energy was 0.3 Eh off.
        expect=[("both contractions of the 8-primitive s shell are written",
                 lambda t: t.count(" S 8") == 2),
                ("the second column's coefficients are there",
                 lambda t: "-0.00016000" in t and "0.55736800" in t)],
    ),
    dict(
        name="orca-ccpvdz-water-24",
        fixture="water_ccpvdz_explicit.gbs",
        exporter="std2ORCA",
        #  The whole cc-pVDZ water deck as written for a calculation that
        #  asks for exponents and coefficients.  ORCA 6.1.1 runs it to the
        #  same 24 functions and energy as its own "cc-pVDZ" keyword; before
        #  #239 it had 23 and the MO panel could not draw it.
        expect=[("24 spherical functions for H2O (O 14, H 5 each)",
                 lambda t: orca_spherical_functions(t, {"O": 1, "H": 2})
                 == 24)],
    ),
    dict(
        name="orca-ecp-per-element",
        fixture="pth_ecp.gbs",
        exporter="std2ORCA",
        expect=[("H named", lambda t: 'NewGTO H "6-31G*" end' in t),
                ("Pt explicit", lambda t: "2.63000000" in t),
                ("ECP still written", lambda t: "NewECP Pt" in t),
                ("every NewECP row has the required leading index column "
                 "and its declared count matches the rows listed (#122)",
                 lambda t: orca_ecp_rows_shape_ok(t))],
    ),
    dict(
        name="orca-ecp-ch3i",
        fixture="ch3i_def2.gbs",
        exporter="std2ORCA",
        #  CH3I with def2-SVP/def2-ECP -- the deck this writes reproduces
        #  ORCA 6.1.1's own built-in def2-ECP to 1e-12 Eh (#122). Real ORCA
        #  input/output round-trip in /home/andy/tmp/ecce/scratch-ecp/
        #  run_patched_def2/p.out: "FINAL SINGLE POINT ENERGY
        #  -336.231481671562".
        expect=[("I's ECP still written", lambda t: "NewECP I" in t),
                ("every NewECP row has the required leading index column "
                 "and its declared count matches the rows listed (#122)",
                 lambda t: orca_ecp_rows_shape_ok(t))],
    ),
    dict(
        name="g16-ecp-ch3i",
        fixture="ch3i_def2.gbs",
        exporter="std2Gaussian-16",
        #  Same CH3I fixture through Gaussian's writer -- cheap to add
        #  alongside the ORCA case, and Gaussian's writer's declared-count-
        #  vs-printed-rows mismatch is fixed in this same change (#122).
        expect=[("I's ECP still written", lambda t: "I-ECP" in t)],
    ),
    dict(
        name="nwchem-ecp-ch3i",
        fixture="ch3i_def2.gbs",
        exporter="std2NWChem",
        expect=[("I's ECP still written", lambda t: "ECP" in t and "I" in t)],
    ),
    dict(
        name="nwchem-aug-named",
        fixture="water_aug_ccpvdz.gbs",
        exporter="std2NWChem",
        #  aug-cc-pVDZ is NWChem's own set of that name (measured by
        #  tests/basisload/nwchem_library_check.py), so it goes by name.
        expect=[("O named", lambda t: 'O library "aug-cc-pVDZ"' in t),
                ("no primitives", lambda t: " S" not in t)],
    ),
    dict(
        name="nwchem-aug-pwcv-explicit",
        fixture="water_aug_pwcvdz.gbs",
        exporter="std2NWChem",
        #  NWChem's library has no hydrogen in aug-cc-pwCVDZ, so the whole
        #  calculation is written out.
        expect=[("no library line", lambda t: "library" not in t),
                ("primitives written", lambda t: "18.7311370" in t)],
    ),
    dict(
        name="orca-no-names-all-explicit",
        fixture="water_numonly.gbs",
        exporter="std2ORCA",
        #  No NameBasis section at all: nothing may be named.
        expect=[("no route card", lambda t: "useRouteCard" not in t),
                ("no named NewGTO", lambda t: '" end' not in t),
                ("primitives written", lambda t: "18.73113700" in t)],
    ),
]


def orca_spherical_functions(text, atoms):
    """Spherical basis functions an ORCA %basis block gives the molecule;
    atoms maps element to count."""
    per = {}
    element = None
    for line in text.splitlines():
        words = line.split()
        if len(words) >= 2 and words[0] == "NewGTO":
            element = words[1]
            per[element] = 0
        elif element and len(words) == 2 and words[0] in "SPDFGHI" \
                and words[1].isdigit():
            per[element] += 2 * "SPDFGHI".index(words[0]) + 1
        elif words == ["end"]:
            element = None
    return sum(per.get(e, 0) * n for e, n in atoms.items())


def fortran_d_notation():
    """No basis data file may use Fortran D exponent notation.

    EDSIGaussianBasisSetLibrary.C reads these values with strtod(), which
    stops at the "D" and returns the mantissa alone: 0.30612488044D-01 is
    read as 0.30612488044, ten times too large. Perl's numeric conversion,
    used by rdStandardGBS.py and the wr*GBS.py writers, does the same.

    11 files and 24045 values were affected when this was found -- among
    them STO-6G, WTBS and the cc-pV*Z files behind cc-pCVDZ and the
    aug-cc-pV*Z diffuse sets. Nothing reported an error; the basis was
    simply wrong.
    """
    import glob
    pattern = re.compile(r"[0-9]D[-+][0-9]")
    findings = []
    for path in sorted(glob.glob(os.path.join(DATA, "*.BAS"))
                       + glob.glob(os.path.join(DATA, "*.POT"))):
        hits = sum(1 for line in open(path, errors="replace")
                   if pattern.search(line))
        if hits:
            findings.append("%s: %d value(s) in Fortran D notation, which "
                            "strtod() reads without the exponent"
                            % (os.path.basename(path), hits))
    return findings


def alias_records_complete():
    """Every basis alias record needs name=, files= AND atoms=.

    gbsNameList() sorts alias->atoms[0] whenever any element is selected,
    and atoms[0] on an empty vector is out of bounds -- a record with no
    atoms= line crashes the Basis Set Tool as soon as its section is
    listed.  One was shipped: LANL2TZ+-ecp, whose atoms= line was simply
    absent, which took the tool down on clicking the ECP section.
    """
    #  Only the real alias files -- the same list EDSIGaussianBasisSetLibrary
    #  reads.  The directory also holds editor backups (ecp~) and
    #  maintenance files, which are stripped when the library is served.
    ALIAS = ("pople", "other_segmented", "correlation_consistent",
             "other_generally_contracted", "ECPOrbital", "DFTOrbital",
             "Charge", "Exchange", "diffuse", "polarization", "rydberg",
             "ecp")
    findings = []
    for name in ALIAS:
        path = os.path.join(DATA, name)
        if not os.path.isfile(path):
            continue
        record = None
        seen = {}
        for line in open(path, errors="replace"):
            line = line.rstrip("\n")
            if line.startswith("name="):
                if record and not seen.get("atoms"):
                    findings.append("%s: %r has no atoms= line" % (name, record))
                record = line.split("=", 1)[1].strip()
                seen = {}
            elif line.startswith("files="):
                seen["files"] = True
            elif line.startswith("atoms="):
                seen["atoms"] = True
        if record and not seen.get("atoms"):
            findings.append("%s: %r has no atoms= line" % (name, record))
    return findings


#  The AO ordering each code prints its MO coefficients in.  Verified by
#  RUNNING the code and reading its own output, never from a manual and
#  never by copying a sibling's block, because getting it wrong is
#  completely silent: the MO isosurface stays smooth and plausible, the
#  electron density stays molecule shaped, and only an integral over the
#  density (trace(P S), which must equal the electron count) shows it.
#
#  ORCA shipped with p declared as x,y,z, copied from Gaussian.  ORCA
#  actually prints "1pz 1px 1py".  Every ORCA p coefficient therefore
#  landed on the wrong Cartesian axis, and every electrostatic potential
#  map came out positive everywhere because the molecule was being drawn
#  with several units of net positive charge (trace(P S) = 14.69 against
#  18 electrons for methanol).
#
#  The tell was internal: ORCA's d and f rows already used its
#  m = 0, +1, -1, +2, -2 convention while p alone did not.  If a new
#  code's p ordering does not follow the same convention as its own d
#  ordering, that is the thing to check first.
MO_ORDERING = {
    #  code .edml stem: (l=1 components, how it was verified)
    "ORCA": (("z", "x", "y"),
             "ORCA 6.1.1 def2-SVP methanol, MOLECULAR ORBITALS block: "
             "0C 1s 2s 3s 1pz 1px 1py 2pz 2px 2py 1dz2 ..."),
    "Gaussian-16": (("x", "y", "z"),
                    "g16 HF/6-31G(d) 5D water, pop=full: "
                    "1S 2S 2PX 2PY 2PZ 3S 3PX 3PY 3PZ 4D 0 4D+1 ..."),
    "Gaussian-09": (("x", "y", "z"), "same printout format as Gaussian-16"),
    "Gaussian-03": (("x", "y", "z"), "same printout format as Gaussian-16"),
    "NWChem": (("x", "y", "z"),
               "NWChem DFT Final Molecular Orbital Analysis, cc-pVDZ water: "
               "Bfn 4 = '1 O px', Bfn 6 = '1 O pz', so a p shell runs x y z"),
    "ECCE-QM": (("x", "y", "z"),
                "ecce-qm's own ao_labels block lists 1px 1py 1pz (libcint order); "
                "d and f were fitted to monomials, and ecce-mocomp gives "
                "c.S.c = 1 for every orbital (tests/launch/ecceqm_test.py)"),
    "MOPAC": (("x", "y", "z"),
              "MOPAC GRAPHF basis order, verified by numerical integration "
              "in tools/mopac/verify_slater_basis.py"),
}


def mo_ordering_matches_the_code():
    """Each code's spherical l=1 ordering, against what the code prints.

    Only the codes whose ordering has actually been checked against a
    real printout are listed; a code absent from MO_ORDERING is not
    silently passed, it is reported as unverified, so adding one forces
    the question to be answered rather than copied.
    """
    CAP = os.path.join(REPO, "data", "client", "cap")
    RETIRED = ("Gaussian-98", "GAMESS-UK", "MetaDyn",
               "NWChemMD", "GROMACS", "MOLCAS",
               "QuantumESPRESSO")

    findings = []
    for entry in sorted(os.listdir(CAP)):
        if not entry.endswith(".edml"):
            continue
        stem = entry[:-5]
        text = open(os.path.join(CAP, entry), errors="replace").read()

        block = re.search(r'<MOOrdering\s+type="spherical".*?</MOOrdering>',
                          text, re.S)
        if block is None:
            continue
        row = re.search(r'<lshell\s+lval="1"([^>]*)>', block.group(0))
        if row is None:
            findings.append("%s: spherical MOOrdering has no l=1 row" % stem)
            continue
        got = tuple(re.findall(r'a\d+="([^"]*)"', row.group(1)))

        if stem in RETIRED:
            continue
        if stem not in MO_ORDERING:
            findings.append(
                "%s declares a spherical MOOrdering but its l=1 order has "
                "never been checked against the code's own MO printout. "
                "Run the code, read the labels, and add it to MO_ORDERING "
                "with the evidence." % stem)
            continue

        want, evidence = MO_ORDERING[stem]
        if got != want:
            findings.append(
                "%s: spherical l=1 order is %s, the code prints %s (%s)"
                % (stem, " ".join(got), " ".join(want), evidence))
    return findings


def orca_ecp_rows_shape_ok(text):
    """Every ORCA NewECP shell's declared count must match its rows, and
    each row must carry the leading index column ORCA 6.1.1 requires
    ("exponent expected in NewECP" otherwise -- #122).

    A shell header line looks like "  p 4" (label, declared count); the
    following "count" lines must each be "<idx> <exponent> <coefficient>
    <power>". Anchored against the row itself (not "a number appears on
    this line somewhere"), the same discipline CLAUDE.md asks of the
    input checker's row-of-primitives rule.
    """
    HEADER = re.compile(r'^\s*([a-z])\s+(\d+)\s*$')
    ROW = re.compile(
        r'^\s*\d+\s+-?\d+\.\d+\s+-?\d+\.\d+\s+\d+\s*$')
    lines = text.splitlines()
    inECP = False
    i = 0
    while i < len(lines):
        line = lines[i]
        if line.startswith("NewECP "):
            inECP = True
            i += 1
            continue
        if inECP and line.strip() == "end":
            inECP = False
            i += 1
            continue
        if inECP:
            m = HEADER.match(line)
            if m:
                count = int(m.group(2))
                for j in range(count):
                    i += 1
                    if i >= len(lines) or not ROW.match(lines[i]):
                        return False
        i += 1
    return True


def name_tables():
    """%NameToBasis in the ORCA and Gaussian 16 writers.

    Every entry was run against the real code (tests/basisload/
    named_basis_check.py) and judged by energy against ECCE's own
    primitives.  This pins a representative set -- a name that silently
    maps to a different basis, or a verified name that goes missing --
    without needing either code.  ECCE name -> keyword, exactly.
    """
    def table(path):
        if path.endswith('.py'):
            # A literal table is read without importing; otherwise import it.
            tree = ast.parse(open(os.path.join(PARSERS, path)).read())
            for node in tree.body:
                if (isinstance(node, ast.Assign) and
                        any(isinstance(t, ast.Name) and t.id == 'NameToBasis'
                            for t in node.targets)):
                    try:
                        return ast.literal_eval(node.value)
                    except ValueError:
                        break
            sys.path.insert(0, PARSERS)
            return importlib.import_module(path[:-3]).NameToBasis
        text = open(os.path.join(PARSERS, path)).read()
        return dict(re.findall(r'\$NameToBasis\{"([^"]+)"\}\s*=\s*"([^"]+)"',
                               text))

    must = {
        "wrORCAGBS.py": {
            "6-31g*": "6-31G*", "cc-pvdz": "cc-pVDZ",
            "aug-cc-pvtz": "aug-cc-pVTZ", "cc-pvtz-dk": "cc-pVTZ-DK",
            "cc-pwcvtz": "cc-pwCVTZ", "aug-cc-pcvdz": "aug-cc-pCVDZ",
            "pc-2": "pc-2", "pcseg-2": "pcseg-2", "iglo-ii": "IGLO-II",
            "def2-svp(p)": "def2-SV(P)", "ahlrichs vdz": "SV",
            "3-21gsp": "3-21GSP", "def2-tzvp": "def2-TZVP"},
        "wrGaussian16GBS.py": {
            "6-31g*": "6-31G*", "6-31++g*": "6-31++G*",
            "cc-pvdz": "cc-pvdz", "def2-svp": "def2SVP",
            "def2-svp(p)": "def2SVPP", "midi!": "midix",
            "dz (dunning)": "d95", "ahlrichs vdz": "SV",
            "dzp (dunning)": "D95**", "sto-6g": "STO-6G",
            "sdd": "SDD", "cbsb7": "CBSB7", "def2-sv": "def2SV",
            "def2-tzv": "def2TZV", "def2-qzv": "def2QZV",
            "lanl2mb": "LanL2MB", "cep-4g": "CEP-4G", "cep-31g": "CEP-31G",
            "cep-121g": "CEP-121G", "epr-ii": "EPR-II", "epr-iii": "EPR-III",
            "ahlrichs tzvp": "TZVP", "6-21g": "6-21G"},
    }
    #  Rejected by the code or a different basis from ECCE's under the
    #  same name: naming any of these must stay impossible.
    never = {
        "wrORCAGBS.py": ["pcseg-0", "3-21g*", "4-31g", "6-31++g",
                         "6-31++g*", "d-aug-cc-pvdz", "cc-pv(d+d)z",
                         "dz (dunning)"],
        "wrGaussian16GBS.py": ["6-31g(3df,3pd)", "cc-pvdz-dk", "cc-pcvdz",
                               "d-aug-cc-pvdz", "pc-2", "iglo-ii",
                               #  same basis as DGDZVP*, but they carry DFT
                               #  fitting sets a route-card name would drop
                               "dzvp (dft orbital)", "dzvp2 (dft orbital)",
                               "tzvp (dft orbital)"],
    }
    problems = []
    for path in must:
        got = table(path)
        for name, kw in must[path].items():
            if got.get(name) != kw:
                problems.append("%s: %r should map to %r, maps to %r"
                                % (path, name, kw, got.get(name)))
        for name in never[path]:
            if name in got:
                problems.append("%s: %r is in the table but the code "
                                "rejects it or its set differs from ECCE's"
                                % (path, name))
    return problems


def run(case):
    path = os.path.join(PARSERS, case["exporter"])
    with open(os.path.join(FIXTURES, case["fixture"])) as handle:
        interpreter = sys.executable
        proc = subprocess.run([interpreter, path], stdin=handle,
                              capture_output=True, text=True, timeout=60,
                              env=dict(os.environ, ECCE_HOME=REPO))
    return proc.stdout, proc.returncode, proc.stderr


def basis_name_rules(verbose):
    """The Basis Set Tool's two name rules, checked against the real library.

    #117 (the filter that makes a 377-entry list usable) and #122 (which
    ECP is offered alongside which orbital basis set) are both decided by
    GBSNameRules, and both fail silently: a filter that is too strict
    makes a set the library really has unreachable, and a missed pairing
    is indistinguishable from the old no-offer behaviour.

    GBSNameRules has no ECCE dependency, so the checks compile with plain
    g++ and run against data/admin/basissets directly -- ONE
    implementation of the rules, exercised by the app and by this test,
    rather than a Python reimplementation that would drift.
    """
    out = os.path.join(HERE, "testBasisNameRules")
    cmd = ["g++", "-O2", "-w", "-I", os.path.join(REPO, "include"),
           "-o", out,
           os.path.join(HERE, "testBasisNameRules.C"),
           os.path.join(REPO, "src/dsm/edsiimpl/GBSNameRules.C")]

    build = subprocess.run(cmd, capture_output=True, text=True)
    if build.returncode != 0:
        return ["could not build testBasisNameRules:\n" + build.stderr]

    run = subprocess.run([out, DATA], capture_output=True, text=True)
    if verbose or run.returncode != 0:
        print(run.stdout, end="")
        if run.stderr:
            print(run.stderr, end="")
    os.unlink(out)

    if run.returncode != 0:
        return [line for line in run.stdout.splitlines()
                if line.strip().startswith("FAIL:")] or ["exited %d" % run.returncode]
    return []


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-v", "--verbose", action="store_true")
    ap.add_argument("--update", action="store_true")
    args = ap.parse_args()

    os.makedirs(EXPECTED, exist_ok=True)
    failures, checks = [], 0

    checks += 1
    port_failures, _ = python_port_test.compare_references()
    reader_failures, _ = python_port_test.reader_agreement()
    failures.extend(port_failures + reader_failures)

    checks += 1
    for finding in fortran_d_notation():
        failures.append("basis data: " + finding)

    checks += 1
    for finding in alias_records_complete():
        failures.append("basis alias: " + finding)

    checks += 1
    for finding in mo_ordering_matches_the_code():
        failures.append("MO ordering: " + finding)

    checks += 1
    for finding in name_tables():
        failures.append("name tables: " + finding)

    checks += 1
    for finding in basis_name_rules(args.verbose):
        failures.append("basis name rules: " + finding)

    checks += 1
    port = subprocess.run([sys.executable,
                           os.path.join(HERE, 'gaussian_python_port_test.py')],
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          universal_newlines=True)
    if port.returncode:
        failures.append('Gaussian Python port: ' + port.stdout + port.stderr)
    elif args.verbose:
        print(port.stdout, end='')

    for case in CASES:
        text, rc, err = run(case)
        if rc != 0:
            failures.append("%s: exporter exited %d\n%s"
                            % (case["name"], rc, err.strip()[:400]))
            continue
        if args.verbose:
            print("--- %s ---\n%s" % (case["name"], text))

        for description, predicate in case["expect"]:
            checks += 1
            if not predicate(text):
                failures.append("%s: %s\n--- emitted ---\n%s"
                                % (case["name"], description, text))

        golden = os.path.join(EXPECTED, case["name"] + ".txt")
        if args.update:
            with open(golden, "w") as handle:
                handle.write(text)
            continue
        checks += 1
        if not os.path.exists(golden):
            failures.append("%s: no golden file -- run with --update and "
                            "review the result before committing it"
                            % case["name"])
        else:
            want = open(golden).read()
            if want != text:
                diff = "".join(difflib.unified_diff(
                    want.splitlines(True), text.splitlines(True),
                    "expected", "emitted"))
                failures.append("%s: output drifted\n%s" % (case["name"], diff))

    if args.update:
        print("golden files regenerated -- review the diff before committing")
        return 0

    print("\n%d checks run" % checks)
    if failures:
        print("\nFAILURES (%d):" % len(failures))
        for f in failures:
            print("  * %s\n" % f)
        print("FAILED")
        return 1
    print("PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
