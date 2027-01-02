#!/usr/bin/env python3
"""
ECCE input-deck checker suite (GitHub #148).

Runs the real ``scripts/parsers/verifyinput`` over checked-in decks and
checks what it says about each one. The checker needs only Python 3;
so do the generator-warning checks. No ECCE services are needed.

    ./run_tests.py            run everything
    ./run_tests.py -v         show every finding, not just the failures

Why this exists
---------------
The checker's whole value is that a user believes it.  Two failure modes
destroy that, and they are not symmetric:

  * A MISSED fault leaves the user exactly where they were -- a job that
    fails in a queue an hour later.  Bad, but no worse than no checker.
  * A FALSE ALARM is worse than no checker.  A user told their working
    deck is broken either wastes an afternoon or, having been wrong
    once, ignores the light forever -- including the time it is right.

So the suite is weighted accordingly.  Every fixture that is a REAL,
working deck must come back clean, and those outnumber the broken ones
deliberately.  When a check cannot be made honestly it must say UNSURE
rather than guess in either direction.

The broken fixtures are real failures, not invented ones:

  * ``g16-garbled-basis`` is the deck from 2026-09-25 whose Gen basis
    block came out as six bytes of binary -- TGBSConfig::dump() handed
    out a pointer into a frozen ostrstream buffer (#146).  Gaussian read
    it as an atomic symbol, printed "Unrecognized atomic symbol" and
    then took a segmentation violation.  The job reached a queue first.
  * ``g16-gen-no-basis`` is the other half of the same afternoon: a
    route card promising /GEN with nothing following it.
"""

import argparse
import atexit
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)

import buildtree  # noqa: E402

CHECKER = os.path.join(ROOT, os.pardir, "scripts", "parsers", "verifyinput")
FIXTURES = os.path.join(HERE, "fixtures")


#  fixture, code, atoms (0 = do not tell it), expected findings.
#
#  An expectation is (level, check).  Every one listed must appear; a BAD
#  the case does not list is a failure, because an unexpected BAD is the
#  false alarm this suite exists to prevent.  Unlisted GOOD and UNSURE
#  findings are allowed -- they are the checker reporting more of what it
#  looked at, which is not a regression.
CASES = [
    #  --- decks that are fine, and must be left alone -----------------
    ("g16-water.g16in",       "Gaussian-16",      3, [("GOOD", "readable"),
                                                      ("GOOD", "geometry"),
                                                      ("GOOD", "route"),
                                                      ("GOOD", "charge")]),
    ("g16-ozone-sci.g16in",   "Gaussian-16",      3, [("GOOD", "geometry")]),
    ("g16-gen-basis.g16in",   "Gaussian-16",      3, [("GOOD", "basis")]),
    #  Words that reach the deck from a dialog choice or a theory name
    #  rather than from a literal in ai.gauss16: the two-digit point
    #  group, the solvent model and solvent, a semi-empirical method.
    ("g16-ethene-pg-smd.g16in", "Gaussian-16",    6, [("GOOD", "route"),
                                                      ("GOOD", "geometry")]),
    ("g16-water-pm6.g16in",   "Gaussian-16",      3, [("GOOD", "route"),
                                                      ("GOOD", "geometry")]),
    #  #1574: a counterpoise deck has a charge and multiplicity pair per
    #  fragment and (Fragment=n) on every atom; both are Gaussian's syntax.
    ("g16-counterpoise.g16in", "Gaussian-16",     6, [("GOOD", "geometry"),
                                                      ("GOOD", "charge"),
                                                      ("GOOD", "electrons"),
                                                      ("GOOD", "fragments")]),
    #  NBO on its ghost-atom fragments stops Gaussian in l607 (#1574).
    ("g16-counterpoise-nbo.g16in", "Gaussian-16", 6, [("GOOD", "geometry"),
                                                      ("UNSURE", "counterpoise")]),
    #  CREST Solvation Shell: the solvent molecule is a $solvent block
    #  before the molecule's xyz part, not part of the molecule.
    ("crest-qcg-methanol.crestin", "CREST",       6, [("GOOD", "solvent"),
                                                      ("GOOD", "geometry"),
                                                      ("GOOD", "electrons")]),
    ("orca-ethane.orcain",    "ORCA",             8, [("GOOD", "route"),
                                                      ("GOOD", "geomblock"),
                                                      ("GOOD", "geometry")]),
    #  #75: the deck a duplicate with final orbitals generates; MORead is a
    #  keyword ECCE writes, so it must not be reported as unknown.
    ("orca-tddft.orcain",     "ORCA",             4, [("GOOD", "excited"),
                                                      ("GOOD", "geometry")]),
    ("g16-td.g16in",          "Gaussian-16",      4, [("GOOD", "excited"),
                                                      ("GOOD", "geometry")]),
    ("orca-moread.orcain",    "ORCA",             3, [("GOOD", "route"),
                                                      ("GOOD", "geometry")]),
    #  #148 "the miss found live": the ECP ORCA deck from
    #  /home/andy/jobs/iodimethane/orca.orcain, whose NewECP rows had no
    #  leading index column -- ORCA 6.1.1 stops on every one of these
    #  with "exponent expected in NewECP" (#122). The %basis block was
    #  covered by no shape check at all until now.
    ("orca-ecp-no-index.orcain", "ORCA",          5, [("BAD", "basis")]),
    #  The same deck, fixed (the index column wrORCAGBS.py now writes).
    ("orca-ecp-ch3i.orcain",  "ORCA",             5, [("GOOD", "basis")]),
    #  An ECP that declares lmax f but lists no 'f' shell. ORCA does NOT
    #  reject this -- it runs on a different potential from the one
    #  intended (-331.301727215604 Eh here, against -336.231481671562 Eh
    #  for the correct deck above). Listed in ACCEPTS_ANYWAY below.
    ("orca-ecp-no-lmax-shell.orcain", "ORCA",     5, [("BAD", "basis")]),
    ("nwchem-ammonia.nw",     "NWChem",           4, [("GOOD", "geometry"),
                                                      ("GOOD", "task")]),
    #  #297: open-shell OH. The TCE deck runs (UCCSD, 7.2.3); the same deck
    #  in the closed-shell ccsd module, and ROHF into the mp2 module, are
    #  stopped by NWChem ("nopen is not zero", "unknown SCFTYPE").
    ("nwchem-oh-uccsd.nw",    "NWChem",           2, [("GOOD", "task")]),
    ("nwchem-oh-ccsd-openshell.nw", "NWChem",     2, [("BAD", "openshell")]),
    ("nwchem-oh-mp2-rohf.nw", "NWChem",           2, [("BAD", "openshell")]),
    #  NH3 plus a dummy centre X (5 atoms, 10 electrons) with a zcoord block
    #  in the geometry; the dummy takes no basis and adds no electrons, and
    #  NWChem tags are case-insensitive.
    ("nwchem-ammonia-dummy-mp2.nw",  "NWChem",     5, [("GOOD", "geometry"),
                                                       ("GOOD", "electrons"),
                                                       ("GOOD", "task")]),
    ("nwchem-ammonia-dummy-ccsd.nw", "NWChem",     5, [("GOOD", "electrons"),
                                                       ("GOOD", "task")]),
    ("nwchem-ammonia-dummy-lowercase.nw", "NWChem", 5, [("GOOD", "geometry"),
                                                        ("GOOD", "electrons")]),
    #  An upper-case directive inside the geometry block is valid NWChem.
    #  The Perl checker called it BAD (its /i on a compiled qr// did
    #  nothing); the Python one deliberately does not (#1331).
    ("nwchem-ammonia-units-upper.nw", "NWChem",   4, [("GOOD", "geometry"),
                                                     ("GOOD", "task")]),
    ("mopac-methane.mopin",   "MOPAC",            5, [("GOOD", "geometry")]),
    ("mopac-ammonia-freq.mopin", "MOPAC",          4, [("GOOD", "geometry"), ("GOOD", "sections")]),
    ("qe-silicon.qein",       "QuantumESPRESSO",  2, [("GOOD", "control"),
                                                      ("GOOD", "system"),
                                                      ("GOOD", "positions")]),
    ("qe-md-berendsen.qein",  "QuantumESPRESSO",  2, [("GOOD", "md")]),
    ("qe-nio-lda-plus-u.qein", "QuantumESPRESSO", 2, [("GOOD", "hubbard")]),
    #  U on Ni without spin polarisation: a warning, never a BAD.
    ("qe-nio-hubbard-card-nospin.qein", "QuantumESPRESSO", 2,
     [("GOOD", "hubbard"), ("UNSURE", "hubbard")]),
    #  The functional in each UPF header (qe-upf/ holds the headers of
    #  Debian quantum-espresso-data files).  Ni PBE + O BLYP is the deck
    #  ai.qe wrote from that library before #945; pw.x stopped with
    #  "conflicting values for icorr".
    ("qe-nio-one-functional.qein", "QuantumESPRESSO", 2, [("GOOD", "functional")]),
    ("qe-nio-mixed-functionals.qein", "QuantumESPRESSO", 2, [("BAD", "functional")]),
    ("qe-nio-input-dft-blyp.qein", "QuantumESPRESSO", 2, [("UNSURE", "functional")]),

    #  #349: line marks and the rules of qe_check.py.  Each broken deck is
    #  qe-silicon.qein with one change.
    ("qe-wrong-namelist.qein", "QuantumESPRESSO", 2, [("BAD", "keywords")]),
    ("qe-unknown-keyword.qein", "QuantumESPRESSO", 2, [("UNSURE", "keywords")]),
    ("qe-wrong-type.qein", "QuantumESPRESSO", 2, [("BAD", "values")]),
    ("qe-nat-mismatch.qein", "QuantumESPRESSO", 2, [("BAD", "nat"), ("BAD", "ntyp")]),
    ("qe-no-pseudo.qein", "QuantumESPRESSO", 2, [("BAD", "pseudopotential")]),
    ("qe-no-ecutwfc.qein", "QuantumESPRESSO", 2, [("BAD", "cutoff")]),
    ("qe-ecutrho-low.qein", "QuantumESPRESSO", 2, [("UNSURE", "cutoff")]),
    ("qe-low-cutoff.qein", "QuantumESPRESSO", 2, [("UNSURE", "cutoff")]),
    ("qe-few-kpoints.qein", "QuantumESPRESSO", 2, [("UNSURE", "k-points")]),
    ("qe-few-kpoints-metal.qein", "QuantumESPRESSO", 1, [("UNSURE", "k-points")]),
    #  Silicon with smearing is still no metal.
    ("qe-few-kpoints-smearing.qein", "QuantumESPRESSO", 2, []),
    ("qe-little-vacuum.qein", "QuantumESPRESSO", 2, [("UNSURE", "vacuum")]),
    ("qe-smearing-no-degauss.qein", "QuantumESPRESSO", 2, [("BAD", "occupations")]),
    ("qe-no-kpoints.qein", "QuantumESPRESSO", 2, [("BAD", "k-points")]),
    ("qe-kgrid-zero.qein", "QuantumESPRESSO", 2, [("BAD", "k-points")]),
    ("qe-ibrav-and-cell.qein", "QuantumESPRESSO", 2, [("BAD", "cell")]),
    ("qe-no-cell.qein", "QuantumESPRESSO", 2, [("BAD", "cell")]),
    ("qe-relax-no-ions.qein", "QuantumESPRESSO", 2, [("BAD", "ions")]),
    ("qe-spin-no-magnetization.qein", "QuantumESPRESSO", 2, [("UNSURE", "spin")]),
    #  Working decks: relax with &IONS and spin set, and ECCE's SCF + band input.
    ("qe-relax-with-ions.qein", "QuantumESPRESSO", 2, [("GOOD", "keywords"), ("GOOD", "k-points")]),
    ("qe-bands-two-inputs.qein", "QuantumESPRESSO", 2, [("GOOD", "geometry"), ("GOOD", "cell")]),
    #  The same for a density of states; settings beside &CONTROL and "/" behind one are legal.
    ("qe-dos-two-inputs.qein", "QuantumESPRESSO", 2, [("GOOD", "geometry"), ("GOOD", "cell"), ("GOOD", "k-points")]),

    #  CP2K decks written by ai.cp2k and run by cp2k.psmp 2025.1.
    ("cp2k-silicon.cp2kin",   "CP2K",             2, [("GOOD", "sections"),
                                                      ("GOOD", "kinds"),
                                                      ("GOOD", "geometry")]),
    #  A kind label (Si_e) is an atom with its own &KIND.
    ("cp2k-kind-label.cp2kin", "CP2K",            2, [("GOOD", "kinds"),
                                                      ("GOOD", "geometry")]),
    ("cp2k-nio-u-opt.cp2kin", "CP2K",             2, [("GOOD", "run"),
                                                      ("GOOD", "spin"),
                                                      ("GOOD", "plus_u")]),

    #  --- the two real failures ---------------------------------------
    #  Three faults, not one: the binary bytes, the basis block they
    #  destroyed, and the terminating blank line the file therefore
    #  does not have.
    ("g16-garbled-basis.g16in", "Gaussian-16",    3, [("BAD", "readable"),
                                                      ("BAD", "basis"),
                                                      ("BAD", "sections")]),
    ("g16-gen-no-basis.g16in",  "Gaussian-16",    3, [("BAD", "basis")]),

    #  --- deck structure: the sections and the spacing between them ---
    ("g16-link0-after-route.g16in", "Gaussian-16",  3, [("BAD", "link0")]),
    ("g16-no-final-blank.g16in",    "Gaussian-16",  3, [("BAD", "sections")]),
    #  A route card Gaussian rejects outright. Validated against
    #  Gaussian's own parser below, not against anyone's reading of
    #  the manual.
    ("g16-unbalanced-parens.g16in", "Gaussian-16",  3, [("BAD", "keywords")]),

    #  --- the basis set being defined, and readable -------------------
    #  A shell that declares five primitives and lists three. The
    #  first version of this check passed it, because the NEXT shell's
    #  header (" S   1  1.00") holds two numbers and was accepted as a
    #  row of primitives.
    ("g16-short-shell.g16in",       "Gaussian-16",  3, [("BAD", "basis")]),
    #  An element in the molecule with no basis anywhere.
    ("g16-element-no-basis.g16in",  "Gaussian-16",  3, [("BAD", "basis")]),

    #  --- a word ECCE would not have written --------------------------
    #  AMBER, never red. An unrecognised word may be a typo or a
    #  perfectly good keyword ECCE simply never emits, and nothing in
    #  the file distinguishes them. (This one is a typo, and Gaussian's
    #  own parser rejects it -- but the checker cannot know that, and
    #  must not pretend to.)
    ("g16-hand-typed-keyword.g16in", "Gaussian-16", 3, [("UNSURE",
                                                         "keywords")]),

    #  --- a stray character typed INSIDE a section --------------------
    #  Reported live 2026-09-25: an "s" added by hand to an NWChem
    #  deck, which stops it running. Every check before these asked
    #  whether a section existed and where it ended; none of them
    #  looked at what was in one, so all three passed without comment.
    ("nwchem-stray-character.nw",   "NWChem",       0, [("BAD", "geometry")]),
    ("g16-stray-character.g16in",   "Gaussian-16",  0, [("BAD", "geometry")]),
    ("orca-stray-character.orcain", "ORCA",         0, [("BAD", "geometry")]),

    #  --- ECCE-QM: decks written by ai.ecceqm, and what ecce-qm refuses ---
    ("ecceqm-water.qmin",        "ECCE-QM",        3, [("GOOD", "keywords"),
                                                      ("GOOD", "method"),
                                                      ("GOOD", "geometry"),
                                                      ("GOOD", "basis"),
                                                      ("GOOD", "electrons")]),
    ("ecceqm-ecp.qmin",          "ECCE-QM",        5, [("GOOD", "keywords"),
                                                      ("GOOD", "basis"),
                                                      ("GOOD", "electrons")]),
    ("ecceqm-ecp-frequency.qmin", "ECCE-QM",       5, [("GOOD", "keywords"),
                                                      ("GOOD", "basis"),
                                                      ("GOOD", "electrons")]),
    ("ecceqm-ecp-no-local.qmin", "ECCE-QM",        0, [("BAD", "basis")]),
    ("ecceqm-ecp-old-library.qmin", "ECCE-QM",     0, [("BAD", "basis")]),
    ("ecceqm-o2-triplet.qmin",   "ECCE-QM",        2, [("GOOD", "method"),
                                                      ("GOOD", "electrons")]),
    ("ecceqm-optimize.qmin",     "ECCE-QM",        3, [("GOOD", "keywords"),
                                                      ("GOOD", "method")]),
    ("ecceqm-optfreq.qmin",      "ECCE-QM",        3, [("GOOD", "keywords"),
                                                      ("GOOD", "method")]),
    ("ecceqm-dummy-constraints.qmin", "ECCE-QM",   5, [("GOOD", "keywords"),
                                                      ("GOOD", "method"),
                                                      ("GOOD", "geometry"),
                                                      ("GOOD", "electrons")]),
    ("ecceqm-bad-constraint.qmin", "ECCE-QM",      5, [("BAD", "constraints")]),
    ("ecceqm-bad-runtype.qmin",  "ECCE-QM",        3, [("BAD", "keywords")]),
    ("ecceqm-bad-method.qmin",   "ECCE-QM",        3, [("BAD", "method")]),
    ("ecceqm-unknown-keyword.qmin", "ECCE-QM",     3, [("BAD", "keywords")]),
    ("ecceqm-parity.qmin",       "ECCE-QM",        3, [("BAD", "electrons")]),
    ("ecceqm-no-geometry.qmin",  "ECCE-QM",        0, [("BAD", "geometry")]),
    ("ecceqm-stray-character.qmin", "ECCE-QM",     0, [("BAD", "geometry")]),
    ("ecceqm-basis-unclosed.qmin", "ECCE-QM",      3, [("BAD", "basis")]),
    ("ecceqm-bad-shell.qmin",    "ECCE-QM",        3, [("BAD", "basis")]),

    #  --- the other things that make a deck unrunnable ----------------
    ("g16-no-geometry.g16in",   "Gaussian-16",    0, [("BAD", "geometry")]),
    ("g16-no-route.g16in",      "Gaussian-16",    3, [("BAD", "route")]),
    ("nwchem-ammonia-no-task.nw", "NWChem",       4, [("BAD", "task")]),
    ("nwchem-fixed-and-zcoord.nw", "NWChem",      4, [("BAD", "constraints")]),
    ("nwchem-zcoord-noautoz.nw",   "NWChem",      4, [("BAD", "constraints")]),
    ("orca-no-route.orcain",    "ORCA",           8, [("BAD", "route")]),
    #  #383: TD-DFT input.  A normal request is clean; nroots/NStates of 0 is
    #  wrong by construction; the others are only worth a word.
    ("orca-tddft-nroots0.orcain", "ORCA",         4, [("BAD", "excited")]),
    ("orca-tddft-ccsd.orcain",  "ORCA",           4, [("UNSURE", "excited")]),
    #  %tddft with Opt follows excited state IRoot: wrong unless IRoot is asked for.
    ("orca-tddft-opt.orcain",   "ORCA",           3, [("BAD", "excited")]),
    ("orca-tddft-opt-iroot.orcain", "ORCA",       3, [("UNSURE", "excited")]),
    #  A functional with its own dispersion and a second correction.
    ("orca-own-dispersion-d3bj.orcain", "ORCA",   3, [("BAD", "dispersion")]),
    #  A near-linear angle with Opt: a note pointing to Cartesian (COPT).
    ("orca-linear-opt.orcain",  "ORCA",           3, [("UNSURE", "coordinates")]),
    ("g16-td-nstates0.g16in",   "Gaussian-16",    4, [("UNSURE", "excited")]),
    ("g16-td-opt.g16in",        "Gaussian-16",    4, [("UNSURE", "excited")]),

    #  --- the atom count disagreeing with the calculation -------------
    ("g16-water.g16in",         "Gaussian-16",    4, [("BAD", "geometry")]),

    #  --- Opt=QST3: one geometry block per structure, counted per block
    ("g16-qst3.g16in",          "Gaussian-16",    3, [("GOOD", "geometry")]),
    ("g16-qst3-block-size.g16in", "Gaussian-16",  3, [("BAD", "geometry")]),

    #  --- honest ignorance, which must not read as either verdict -----
    #  A checkpoint geometry is not a missing geometry.
    ("g16-geom-check.g16in",    "Gaussian-16",    0, [("UNSURE", "geometry")]),
    #  No structural rules for this code: say so, do not imply approval.
    ("g16-water.g16in",         "GAMESS-US",      3, [("UNSURE", "code")]),
]


def run(fixture, code, atoms):
    cmd = [sys.executable, CHECKER, "-f", os.path.join(FIXTURES, fixture)]
    if code:
        cmd += ["-c", code]
    if atoms:
        cmd += ["-a", str(atoms)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    findings = []
    for line in p.stdout.splitlines():
        parts = line.split("|", 3)
        if len(parts) == 4:
            findings.append((parts[0], parts[2], parts[3]))
    return p.returncode, findings


#  ---------------------------------------------------------------------
#  The dialog, built for real.
#
#  The most expensive bug class in this port is a wx3.2/GTK3 dialog that
#  crashes while being constructed (#78) or shortly after Show() returns
#  (the layout-reentrancy class).  A compile does not reach either, and
#  neither does anything above -- so the new dialog gets built, sized,
#  laid out and destroyed on a headless X server.  It SKIPs without a
#  compiler or Xvfb, an environment fact; a build tree that ctest gave
#  (--build) but that is missing or does not link FAILS (buildtree.py).
SMOKE = os.path.join(HERE, "dialog_smoke.C")

LIBS = ["eccecomm", "eccercmd", "eccewxgui", "eccewxplotctrl",
        "eccewxthings", "eccedsi", "eccercmd", "eccedav", "eccecipc", "eccefaces",
        "eccexml", "eccetdat", "eccedock", "ecceutil"]


def which(name):
    for directory in os.environ.get("PATH", "").split(os.pathsep):
        candidate = os.path.join(directory, name)
        if os.access(candidate, os.X_OK):
            return candidate
    return None


def dialog_smoke(verbose, tree, libssh):
    """Returns (ran, ok, reason)."""
    if not os.path.isdir(tree):
        return (buildtree.given(), not buildtree.given(),
                "no build tree at %s" % tree)
    #  pkg-config supplies the hdf5/GTK flags below; without it, skip.
    for tool in ("g++", "wx-config", "Xvfb", "pkg-config"):
        if not which(tool):
            return (False, True, "no %s" % tool)
    if libssh is None:
        libssh = subprocess.run(["pkg-config", "--exists", "libssh"]).returncode == 0

    #  CLEANED UP, ALWAYS. On the reporting machine /tmp is a tmpfs, so
    #  every directory left here is RAM that never comes back: 252 of
    #  them across a day of runs held 2 GB and pushed the machine into
    #  swap. A test that leaks its workspace is a test that gets
    #  turned off.
    import shutil
    import tempfile
    work = tempfile.mkdtemp(prefix="ecce-verify-smoke")
    atexit.register(shutil.rmtree, work, True)
    binary = os.path.join(work, "dialog_smoke")
    calced = os.path.join(ROOT, os.pardir, "src", "apps", "calced")

    def wxflags(what):
        p = subprocess.run(["wx-config", what], capture_output=True,
                           text=True)
        return p.stdout.split()

    cmd = (["g++", "-std=c++17", "-o", binary, SMOKE,
            os.path.join(calced, "VerifyReportDialog.C"),
            os.path.join(calced, "InputVerifier.C"),
            "-I" + os.path.join(ROOT, os.pardir, "include"),
            "-I" + calced]
           + wxflags("--cxxflags")
           + ["-L" + tree] + ["-l" + lib for lib in LIBS]
           + ["--libs=core,base,adv,html,gl,aui"] + ["-lxerces-c", *__import__("subprocess").run(["pkg-config", "--libs", "hdf5"], capture_output=True, text=True).stdout.split(), "-lmosquitto"])
    #  wx-config --libs takes its component list as an argument, which
    #  the line above cannot express; build it properly.
    cmd = [c for c in cmd if not c.startswith("--libs=")]
    p = subprocess.run(["wx-config", "--libs", "core,base,adv,html,gl,aui"],
                       capture_output=True, text=True)
    #  libeccercmd's SSH transport needs libssh when the build has it (#1368);
    #  eccewxgui calls GTK itself.
    gtk = subprocess.run(["pkg-config", "--libs", "gtk+-3.0"],
                         capture_output=True, text=True).stdout.split()
    cmd = cmd[:-1] + p.stdout.split() + gtk + ["-lxerces-c", *__import__("subprocess").run(["pkg-config", "--libs", "hdf5"], capture_output=True, text=True).stdout.split(), "-lmosquitto"] + (["-lssh"] if libssh else []) + ["-lssl", "-lcrypto"]

    build = subprocess.run(cmd, capture_output=True, text=True)
    if build.returncode != 0:
        if verbose:
            print(build.stderr[-2000:])
        return (buildtree.given(), not buildtree.given(),
                "the harness did not link against %s" % tree)

    #  A display of its own, and a home of its own: this must not touch
    #  the running user's ECCE state.
    sys.path.insert(0, os.path.join(ROOT, "apps"))
    import xdisplay
    try:
        xvfb = xdisplay.Display().__enter__()
    except xdisplay.DisplayUnavailable as exc:
        return (False, True, "no display: %s" % exc)
    display = xvfb.name
    try:
        home = os.path.join(work, "home")
        os.makedirs(home, exist_ok=True)
        env = dict(os.environ)
        env["DISPLAY"] = display
        env["HOME"] = home
        env["ECCE_REALUSERHOME"] = home
        env["ECCE_HOME"] = os.path.abspath(os.path.join(ROOT, os.pardir))
        run = subprocess.run([binary], capture_output=True, text=True,
                             env=env, timeout=120)
        if verbose or run.returncode != 0:
            print(run.stdout)
            print(run.stderr)
        return (True, run.returncode == 0,
                "exit %d" % run.returncode)
    finally:
        xvfb.__exit__(None, None, None)


#  ---------------------------------------------------------------------
#  The route-card rules, checked against Gaussian's own parser.
#
#  Gaussian ships `testrt`, which parses a route card exactly as the
#  real program does and exits non-zero on anything it would reject.
#  verifyinput deliberately does NOT call it -- ECCE submits to remote
#  machines, so the client doing the checking is the machine least
#  likely to have Gaussian on it, and a check that degrades to "unsure"
#  on most installations is not a check.
#
#  It is used HERE instead, which is the right place for it: the rules
#  in verifyinput are reverse-engineered, and this is what stops them
#  drifting from what Gaussian actually does. Every route card the
#  checker passes must be one Gaussian accepts, and the route card it
#  rejects must be one Gaussian rejects.
#
#  This is also how the empty-parentheses trap was found. "Freq=()"
#  looks like a mistake and ECCE emits it on nearly every deck --
#  Gaussian accepts it. A rule written from intuition would have
#  condemned the entire corpus.
TESTRT_CANDIDATES = [
    os.path.join(os.environ.get("GAUSS_EXEDIR", ""), "testrt"),
    "/opt/gaussian/g16/testrt",
    "/opt/gaussian/g09/testrt",
    "/usr/local/g16/testrt",
]


def find_testrt():
    for candidate in TESTRT_CANDIDATES:
        if candidate and os.access(candidate, os.X_OK):
            return candidate
    return None


def route_of(path):
    """The route card: from the first '#' line to the next blank one."""
    route, started = [], False
    for line in open(path, errors="replace"):
        line = line.rstrip("\n")
        if not started and line.lstrip().startswith("#"):
            started = True
        if started:
            if not line.strip():
                break
            route.append(line)
    return route


def testrt_agreement(verbose):
    """Returns (ran, failures, checked)."""
    testrt = find_testrt()
    if not testrt:
        return (False, 0, 0)

    import shutil
    import tempfile
    failures, checked = 0, 0
    work = tempfile.mkdtemp(prefix="ecce-testrt")
    atexit.register(shutil.rmtree, work, True)

    for fixture, code, _atoms, expected in CASES:
        if not code.startswith("Gaussian"):
            continue
        path = os.path.join(FIXTURES, fixture)
        route = route_of(path)
        if not route:
            continue

        p = subprocess.run([testrt], input="\n".join(route) + "\n\n",
                           capture_output=True, text=True, cwd=work,
                           timeout=60)
        accepted = (p.returncode == 0 and "QPErr" not in p.stdout)

        #  testrt can only speak about the ROUTE CARD, so only the
        #  checker's route-card findings may be compared with it. A
        #  deck with a broken basis block has a perfectly good route
        #  card, and testrt accepting it says nothing about the deck.
        #
        #  Which rule reached the verdict does not have to match: a
        #  %-directive inside the route card is a Link 0 fault here
        #  and a syntax error to Gaussian, and those are the same
        #  finding about the same lines.
        _rc, findings = run(fixture, code, 0)
        routeFindings = [(level, check) for level, check, _m in findings
                         if check in ("keywords", "link0", "route")]
        weExpectBad = any(level == "BAD" for level, _check in routeFindings)

        #  An explicit "could not judge" is not a claim, so the oracle
        #  cannot contradict it. The checker reports an unrecognised
        #  word as UNSURE on purpose: it may be a typo or a valid
        #  keyword ECCE never emits, and the file does not say which.
        #  Gaussian rejecting it confirms this one was a typo -- and
        #  the checker was still right not to assert that.
        declined = any(level == "UNSURE" and check == "keywords"
                       for level, check in routeFindings)
        if declined and not weExpectBad:
            if verbose:
                print("      testrt %s %s (checker declined to judge)"
                      % ("accepts" if accepted else "rejects", fixture))
            continue
        checked += 1

        if weExpectBad and accepted:
            print("FAIL  testrt accepts a route card we call wrong: %s"
                  % fixture)
            failures += 1
        elif not weExpectBad and not accepted:
            print("FAIL  testrt rejects a route card we pass: %s" % fixture)
            if verbose:
                print(p.stdout[-600:])
            failures += 1
        elif verbose:
            print("      testrt %s %s"
                  % ("accepts" if accepted else "rejects", fixture))

    return (True, failures, checked)



#  ---------------------------------------------------------------------
#  The checker's verdicts, against the codes themselves.
#
#  testrt covers Gaussian's route card and nothing else. This runs the
#  WHOLE deck through the real program and asks whether it survives
#  that program's own input parsing -- which is the only authority on
#  the question the checker is trying to answer.
#
#  It does not wait for a calculation. A deck that gets past parsing
#  has told us what we asked; the run is killed at that point, which
#  is why the timeouts are short. Broken decks are the fast case
#  anyway: NWChem rejects one in 0.2s.
#
#  EXIT STATUS IS NOT THE SIGNAL, and assuming it would have made this
#  test lie. MOPAC exits 0 on a deck it has refused, writing the
#  complaint into its output file instead; Gaussian returns non-zero
#  for a failure to converge as readily as for a syntax error. Each
#  code is asked in its own terms.
CODE_RUNNERS = {
    "NWChem": {
        "binaries": ["nwchem"],
        "suffix":   ".nw",
        #  Exits 2 and says so on stdout.
        "rejected": re.compile(r"input error|There is an error in the input",
                               re.I),
        "timeout":  60,
    },
    "MOPAC": {
        "binaries": ["mopac"],
        "suffix":   ".mop",
        "rejected": re.compile(r"error|unrecognized|not recognized", re.I),
        "timeout":  60,
        #  Writes its answer beside the input, not to stdout.
        "output":   ".out",
    },
    "ORCA": {
        "binaries": ["/opt/orca/orca_6_1_1_linux_x86-64_shared_openmpi418_"
                     "nodmrg/orca", "orca"],
        #  GNOME's screen reader is also /usr/bin/orca.
        "sibling":  "orca_2mkl",
        "suffix":   ".inp",
        #  "input.*error" used to match this ORCA ECP failure by
        #  ACCIDENT: its one real diagnostic line is "[file orca_main/
        #  main_input_geom_basis.cpp, line 1046]: Error: exponent
        #  expected in NewECP", and "input" is a substring of the
        #  SOURCE FILENAME, not a meaningful signal -- the pattern
        #  happened to match without ever looking at the actual error.
        #  Match ORCA's own "Error:" prefix and the NewECP diagnostics
        #  it pairs with (#148) explicitly instead.
        "rejected": re.compile(r"aborting the run|error.*reading|"
                               r"input.*error|"
                               r"Error:.*(NewECP|exponent expected|"
                               r"index number expected|exceeds lmax)",
                               re.I),
        "timeout":  90,
    },
    #  Our own engine: its parser is the oracle for the ECCE-QM rules.  It
    #  prints "ecce-qm: <reason>" on stderr and exits 2 on an input it
    #  refuses; the build tree's binary is used when none is installed.
    "ECCE-QM": {
        "binaries": ["ecce-qm",
                     os.path.join(os.path.dirname(os.path.dirname(HERE)),
                                  "build-cmake", "src", "qm", "ecce-qm")],
        "suffix":   ".qmin",
        "rejected": re.compile(r"^ecce-qm: ", re.M),
        "timeout":  120,
    },
    "Gaussian-16": {
        "binaries": ["/opt/gaussian/g16/g16"],
        "suffix":   ".gjf",
        "rejected": re.compile(r"Error termination via Lnk1e", re.I),
        #  Printed by the first link, which reads the deck. Without it the
        #  run says nothing about the deck.
        "started":  re.compile(r"^ *Entering Link 1 ", re.M),
        "timeout":  90,
        "stdin":    True,
        "env":      lambda g16: {"GAUSS_EXEDIR": os.path.dirname(g16),
                                 "g16root": os.path.dirname(os.path.dirname(g16))},
    },
}


def code_binary(spec):
    for candidate in spec["binaries"]:
        if os.path.isabs(candidate):
            found = candidate if os.access(candidate, os.X_OK) else None
        else:
            found = which(candidate)
        if found and spec.get("sibling"):
            here = os.path.dirname(os.path.realpath(found))
            if not os.path.exists(os.path.join(here, spec["sibling"])):
                found = None
        if found:
            return found
    return None


def code_rejects(code, path, work):
    """Did the real program refuse this deck? None if it could not run."""
    spec = CODE_RUNNERS.get(code)
    if not spec:
        return None
    binary = code_binary(spec)
    if not binary:
        return None

    import shutil
    deck = os.path.join(work, "case" + spec["suffix"])
    shutil.copyfile(path, deck)

    env = dict(os.environ)
    if spec.get("env"):
        env.update(spec["env"](binary))
    env["GAUSS_SCRDIR"] = work

    #  errors="replace" is not tidiness. The deck that matters most
    #  here is the one whose basis block came out as raw binary, and
    #  Gaussian ECHOES those bytes back in its output -- so decoding
    #  strictly made the harness die on precisely the case it exists
    #  to check.
    try:
        if spec.get("stdin"):
            with open(deck, "rb") as handle:
                p = subprocess.run([binary], stdin=handle, cwd=work, env=env,
                                   capture_output=True, text=True,
                                   errors="replace",
                                   timeout=spec["timeout"])
        else:
            p = subprocess.run([binary, os.path.basename(deck)], cwd=work,
                               env=env, capture_output=True, text=True,
                               errors="replace",
                               timeout=spec["timeout"])
        said = (p.stdout or "") + (p.stderr or "")
    except subprocess.TimeoutExpired:
        #  Still running when time ran out means it got past parsing,
        #  which is the whole question.
        return False

    if spec.get("started") and not spec["started"].search(said):
        return None

    if spec.get("output"):
        beside = os.path.splitext(deck)[0] + spec["output"]
        if os.path.exists(beside):
            said += open(beside, errors="replace").read()

    return bool(spec["rejected"].search(said))


#  Decks the checker calls wrong that the code nonetheless ACCEPTS.
#
#  Not false alarms -- the opposite. Each of these runs and produces
#  something useless, which is worse than being refused, because
#  nothing tells the user. The code's parser is the authority on
#  whether a deck is syntactically legal; it is not the authority on
#  whether the calculation means anything, and this is the gap the
#  checker exists to cover.
#
#  Listed one by one, with what the code actually does, so the
#  distinction is recorded rather than waved at -- and so a NEW
#  disagreement still fails the suite.
ACCEPTS_ANYWAY = {
    "g16-element-no-basis.g16in":
        "runs with two hydrogens that have no basis functions at all "
        "(Gaussian warns, exits 0)",
    "nwchem-ammonia-no-task.nw":
        "reads the whole file and then does nothing, exiting 0",
    "nwchem-fixed-and-zcoord.nw":
        "accepts the input and stops at the first optimizer step with "
        "'cartesian constraints+internals' (#306)",
    "nwchem-zcoord-noautoz.nw":
        "optimizes with the zcoord constraints ignored, exiting 0 (#306)",
    "orca-tddft-opt.orcain":
        "optimises the first excited state instead of the ground state",
    "orca-own-dispersion-d3bj.orcain":
        "adds a second dispersion correction to a functional that has one",
    "orca-no-route.orcain":
        "runs on its own defaults rather than what was asked for",
    "orca-ecp-no-lmax-shell.orcain":
        "runs to completion on a different potential from the one "
        "intended (-331.301727215604 Eh here, against "
        "-336.231481671562 Eh for the deck with the lmax shell present)",
}


def codes_agreement(verbose):
    """Returns (ran, failures, checked, notRun): decks a code has judged, and
    code -> decks its program could not be run on, for the codes installed."""
    import shutil
    import tempfile
    failures, checked, notRun = 0, 0, {}

    for fixture, code, _atoms, expected in CASES:
        if code not in CODE_RUNNERS:
            continue
        path = os.path.join(FIXTURES, fixture)
        if not os.path.exists(path):
            continue

        work = tempfile.mkdtemp(prefix="ecce-oracle")
        try:
            refused = code_rejects(code, path, work)
        finally:
            #  A Gaussian run leaves its scratch here, so this is the
            #  worst of the leaks: one directory per fixture per run.
            shutil.rmtree(work, True)
        if refused is None:
            if code_binary(CODE_RUNNERS[code]):
                notRun[code] = notRun.get(code, 0) + 1
            continue
        checked += 1

        _rc, findings = run(fixture, code, 0)
        weSayBad = any(level == "BAD" for level, _c, _m in findings)

        #  ONLY ONE DIRECTION IS A FAILURE HERE.
        #
        #  If the checker calls a deck wrong, the code must refuse it
        #  -- that is the false alarm this whole suite exists to
        #  prevent, and the code is the authority.
        #
        #  The other way round is not a failure: the checker is
        #  deliberately narrow and lets through everything it cannot
        #  judge from the file's structure. A deck the code refuses
        #  for a reason the checker does not look for is a MISS, which
        #  is the cheap failure, and reporting it as an error would
        #  push towards guessing.
        if weSayBad and not refused and fixture in ACCEPTS_ANYWAY:
            if verbose:
                print("      %-32s we:bad  %s accepts it -- %s"
                      % (fixture, code, ACCEPTS_ANYWAY[fixture]))
        elif weSayBad and not refused:
            print("FAIL  %s: we call it wrong, %s accepts it"
                  % (fixture, code))
            print("        Either the check is a false alarm, or the deck "
                  "runs and produces nonsense -- if the second, add it to "
                  "ACCEPTS_ANYWAY with what the code does.")
            failures += 1
        elif verbose:
            print("      %-32s we:%-5s %s:%s" %
                  (fixture, "bad" if weSayBad else "ok", code,
                   "refuses" if refused else "accepts"))

    return (checked > 0, failures, checked, notRun)


def standin_checks():
    """A g16 that stops before it reads the deck has not judged it; one that
    is found gets its own folder in GAUSS_EXEDIR."""
    import shutil
    import tempfile
    work = tempfile.mkdtemp(prefix="ecce-standin")
    spec, runners = CODE_RUNNERS["Gaussian-16"], dict(CODE_RUNNERS)
    problems = 0
    try:
        g16 = os.path.join(work, "g16")
        deck = os.path.join(FIXTURES, "g16-no-route.g16in")
        judging = ('echo " Entering Link 1 = $GAUSS_EXEDIR/l1.exe PID= 1."\n'
                   'echo " Error termination via Lnk1e in l1.exe"\nexit 1\n')
        CODE_RUNNERS.clear()
        CODE_RUNNERS["Gaussian-16"] = dict(spec, binaries=[g16])
        for name, body, want in (
                ("a g16 that never started counts as not run",
                 'echo " Entering Gaussian System, Link 0=g16"\n'
                 'echo "No executable for file l1.exe."\nexit 139\n', None),
                ("GAUSS_EXEDIR is the folder of the g16 found",
                 '[ "$GAUSS_EXEDIR" = "%s" ] || exit 139\n%s' % (work, judging), True)):
            with open(g16, "w") as handle:
                handle.write("#!/bin/sh\n" + body)
            os.chmod(g16, 0o755)
            run_ = os.path.join(work, "run")
            os.mkdir(run_)
            got = code_rejects("Gaussian-16", deck, run_)
            shutil.rmtree(run_)
            ran, failed, checked, notRun = codes_agreement(False)
            good = got is want and ran == (want is not None) and \
                (want is not None or (not failed and not checked and notRun["Gaussian-16"] > 0))
            print("%s  %s" % ("ok  " if good else "FAIL", name))
            problems += not good
    finally:
        CODE_RUNNERS.clear()
        CODE_RUNNERS.update(runners)
        shutil.rmtree(work, True)
    return problems


#  Generators report a combination they know is bad on stderr and still write
#  the deck; CalcEd turns the line into a Verify finding.  (name, ai script,
#  template, param lines, anchor).  The anchor must appear in the deck.
WARN_CASES = [
    ("orca-raman-b3lyp-analytic", "ai.orca", "orca.tpl",
     ["Category: DFT", "Theory: DFT", "RunType: Vibration", "Charge: 0",
      "ChemSys.Multiplicity: 1", "ES.Theory.DFT.XCFunctionals: B3LYP",
      "ES.Runtype.Vibration.UseRaman: 1",
      "ES.Runtype.Vibration.Method: Analytic"], "Polar"),
    ("g16-raman-numerical-2nd", "ai.gauss16", "g16.tpl",
     ["Category: DFT", "Theory: RDFT", "RunType: Vibration", "Charge: 0",
      "ChemSys.Multiplicity: 1", "ES.Theory.DFT.XCFunctionals: B3LYP",
      "ES.Runtype.Vibration.ComputeRaman: 1",
      "ES.Runtype.Vibration.Method: Numerical 2nd Derivative"], "Freq="),
]


#  Decks the real ai.orca writes for dialog settings: the checker must know
#  every word on their '!' line.  (name, basis route name, param lines)
ORCA_DECKS = [
    ("gradient", "def2-SVP", ["RunType: Gradient"]),
    ("nmr", "def2-SVP", ["RunType: Magnetic"]),
    ("neb-ci", "def2-SVP", ["RunType: Transition State (NEB-CI)"]),
    ("cpcm-acetonitrile", "def2-SVP",
     ["ES.Theory.SCF.UseSolvation: 1", "ES.Theory.SCF.SolvationModel: CPCM",
      "ES.Theory.SCF.Solvent: acetonitrile"]),
    ("cpcm-thf", "def2-SVP",
     ["ES.Theory.SCF.UseSolvation: 1", "ES.Theory.SCF.SolvationModel: CPCM",
      "ES.Theory.SCF.Solvent: THF"]),
    ("defgrid1", "def2-SVP", ["ES.Theory.DFT.Grid: DefGrid1"]),
    ("rijcosx-def2-jk", "def2-SVP",
     ["ES.Theory.SCF.RIMode: RIJCOSX", "ES.Theory.SCF.RIJCOSXAuxBasis: def2/JK"]),
    ("double-hybrid-tzvp", "def2-TZVP", ["ES.Theory.DFT.XCFunctionals: B2PLYP"]),
    ("dlpno-ccpvtz", "cc-pVTZ", ["Category: CC", "Theory: DLPNO-CCSD(T)"]),
]


def generated_orca_decks():
    import shutil
    import tempfile
    failures = 0
    parsers = os.path.join(ROOT, os.pardir, "scripts", "parsers")
    base = {"Category": "DFT", "Theory": "RDFT", "RunType": "Energy",
            "Charge": "0", "ChemSys.Multiplicity": "1",
            "ES.Theory.DFT.XCFunctionals": "B3LYP"}
    water = "O 0.0 0.0 0.1\nH 0.0 0.76 -0.47\nH 0.0 -0.76 -0.47\n"
    for name, basis, extra in ORCA_DECKS:
        work = tempfile.mkdtemp(prefix="ecce-orcawords-")
        try:
            shutil.copy(os.path.join(parsers, "orca.tpl"), os.path.join(work, "t.tpl"))
            with open(os.path.join(work, "w.frag"), "w") as f:
                f.write("# frag\nnum_atoms: 3\ntitle: water\n"
                        "atom_info: symbol\natom_list:\n" + water)
            with open(os.path.join(work, "neb_product.xyz"), "w") as f:
                f.write("3\nproduct\n" + water)
            with open(os.path.join(work, "w.basis"), "w") as f:
                f.write("useRouteCard %s\n" % basis)
            params = dict(base)
            params.update(line.split(": ", 1) for line in extra)
            with open(os.path.join(work, "w.param"), "w") as f:
                f.write("".join("%s: %s\n" % kv for kv in params.items()))
            env = dict(os.environ, ECCE_HOME=os.path.join(ROOT, os.pardir))
            p = subprocess.run([sys.executable, os.path.join(parsers, "ai.orca"),
                                "-p", "-f", "-b", "-n", "w", "-t", "t.tpl"],
                               cwd=work, env=env, capture_output=True, text=True)
            deck = os.path.join(work, "t.tpl")
            with open(deck) as f:
                route = next((l for l in f if l.startswith("!")), "")
            amber = [m for level, check, m in run(deck, "ORCA", 0)[1]
                     if level == "UNSURE" and check == "keywords"]
            if p.returncode or amber:
                failures += 1
                print("FAIL  generated ORCA deck %s: %s" % (name, route.strip()))
                for m in amber or [p.stderr.strip()]:
                    print("        %s" % m)
            else:
                print("ok    generated ORCA deck %s: every word known" % name)
        finally:
            shutil.rmtree(work, ignore_errors=True)
    return failures


def generator_warnings():
    """Each case must exit 0, write a deck holding the anchor, and print
    exactly one well-formed warning line naming that anchor."""
    import shutil
    import tempfile
    failures = 0
    parsers = os.path.join(ROOT, os.pardir, "scripts", "parsers")
    for name, script, tpl, params, anchor in WARN_CASES:
        work = tempfile.mkdtemp(prefix="ecce-genwarn-")
        try:
            #  ai.<code> overwrites its -t file, so never the repo's own.
            shutil.copy(os.path.join(parsers, tpl), os.path.join(work, "t.tpl"))
            with open(os.path.join(work, "w.frag"), "w") as f:
                f.write("# frag\nnum_atoms: 3\ntitle: water\n"
                        "atom_info: symbol\natom_list:\n"
                        "O 0.0 0.0 0.1\nH 0.0 0.76 -0.47\nH 0.0 -0.76 -0.47\n")
            with open(os.path.join(work, "w.basis"), "w") as f:
                f.write("useRouteCard 6-31G\n")
            with open(os.path.join(work, "w.param"), "w") as f:
                f.write("\n".join(params) + "\n")
            env = dict(os.environ, ECCE_HOME=os.path.join(ROOT, os.pardir))
            p = subprocess.run([sys.executable, os.path.join(parsers, script),
                                "-p", "-f", "-b", "-n", "w", "-t", "t.tpl"],
                               cwd=work, env=env, capture_output=True,
                               text=True)
            with open(os.path.join(work, "t.tpl")) as f:
                deck = f.read()
            lines = [l for l in p.stderr.splitlines() if " warning [" in l]
            problems = []
            if p.returncode != 0:
                problems.append("exit status %d, wanted 0" % p.returncode)
            if anchor not in deck:
                problems.append("deck lacks anchor %r" % anchor)
            pat = r"^%s warning \[%s\]: \S.*$" % (re.escape(script),
                                                   re.escape(anchor))
            if len(lines) != 1 or not re.match(pat, lines[0]):
                problems.append("stderr is not one well-formed warning: %r"
                                % p.stderr)
            if problems:
                failures += 1
                print("FAIL  generator warning: %s" % name)
                for x in problems:
                    print("        %s" % x)
            else:
                print("ok    generator warning: %s" % name)
        finally:
            shutil.rmtree(work, ignore_errors=True)
    return failures


def compatibility_checks():
    """Keep the caller contract, Perl quirks and UPF readers in step."""
    import runpy
    import tempfile

    failures = 0
    usage = b"usage: verifyinput -f <input file> -c <code> [-a <atoms>]\n"
    with tempfile.TemporaryDirectory(prefix="ecce-verify-contract-") as work:
        empty = os.path.join(work, "empty deck.in")
        with open(empty, "wb"):
            pass
        missing = os.path.join(work, "missing deck.in")
        cases = [([], 2, b"", usage), (["-h"], 0, b"", usage),
                 (["-f", empty], 1, b"BAD|0|file|The input file is empty.\n", b""),
                 (["-f", missing], 1,
                  ("BAD|0|file|There is no input file at %s.\n" % missing).encode(), b"")]
        for args, status, stdout, stderr in cases:
            p = subprocess.run([sys.executable, CHECKER] + args, capture_output=True)
            if (p.returncode, p.stdout.replace(b"\r\n", b"\n"),
                    p.stderr.replace(b"\r\n", b"\n")) != (status, stdout, stderr):
                print("FAIL  checker CLI contract: %r" % args)
                failures += 1

        deck = os.path.join(work, "deck.in")
        with open(deck, "wb") as handle:
            handle.write(b"H 0 0 0\n")
        p = subprocess.run([sys.executable, CHECKER, "-f", deck], capture_output=True)
        error = ("Modification of non-creatable array value attempted, subscript -1 at "
                 "%s line 142.\n" % CHECKER).encode()
        if p.returncode != 255 or p.stdout or p.stderr.replace(b"\r\n", b"\n") != error:
            print("FAIL  first-line atom compatibility")
            failures += 1

        for value, box, warning in [("Inf", False, False), ("NaN", False, False),
                                     ("20x", False, True), ("x", True, True)]:
            with open(deck, "w") as handle:
                handle.write("size_x = %s\n" % value)
            p = subprocess.run([sys.executable, CHECKER, "-f", deck, "-c", "Vina"],
                               capture_output=True, text=True)
            stderr = ('Argument "%s" isn\'t numeric in numeric le (<=) at '
                      'keywords line 880.\n' % value) if warning else ""
            if (p.returncode != 1 or ("|box|" in p.stdout) != box or p.stderr != stderr):
                print("FAIL  Vina numeric-prefix compatibility: %s" % value)
                failures += 1

        with open(os.path.join(FIXTURES, "ecceqm-water.qmin")) as handle:
            ecceqm = handle.read()
        for row, bad in [("bond x 2 bad 1 4", False), ("bond 1 2 0 1 x", True)]:
            with open(deck, "w") as handle:
                handle.write(ecceqm + "\nscan\n" + row + "\nend\n")
            p = subprocess.run([sys.executable, CHECKER, "-f", deck, "-c", "ECCE-QM"],
                               capture_output=True, text=True)
            if ("|scan|" in p.stdout) != bad:
                print("FAIL  ECCE-QM scan precedence compatibility: %s" % row)
                failures += 1

        sys.path.insert(0, os.path.dirname(CHECKER))
        checker = runpy.run_path(CHECKER)
        names = ["", "lda", "SLA PZ", "SLA PW PBE PBE", "SLA PW PBX PBC",
                 "SLA PW PSX PSC", "SLA PW RPB PBC", "SLA PZ NOGX NOGC",
                 "SLA PW NOGX NOGC", "SLA LYP B88 BLYP", "SLA PW GGX GGC",
                 "  custom   functional  ", "X Y Z W ignored"]
        paths = []
        for i, text in enumerate([
                '<PP_HEADER functional="SLA PW PBE PBE"/>\n',
                '  SLA LYP B88 BLYP Exchange-Correlation functional\n',
                '\n' * 399 + 'functional="LDA"\n',
                '\n' * 400 + 'functional="LDA"\n',
                'no header\n']):
            path = os.path.join(work, "header%d.UPF" % i)
            with open(path, "w") as handle:
                handle.write(text)
            paths.append(path)
        paths.append(missing)
        # The generator's byte API and the checker's text API must agree.
        from qe_functional import canonical, of_file
        actual = [canonical(name.encode()).decode() for name in names]
        actual += [of_file(path).decode() for path in paths]
        expected = [checker["qeCanonical"](name) for name in names]
        expected += [checker["qeFunctionalOfFile"](path) for path in paths]
        if actual != expected:
            print("FAIL  QE functional compatibility")
            failures += 1
    if not failures:
        print("ok    checker CLI and QE functional compatibility")
    return failures


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-v", "--verbose", action="store_true")
    buildtree.add_argument(ap)
    ap.add_argument("--libssh", type=int, choices=(0, 1),
                    help="whether the build links libssh (ctest passes "
                         "CMake's LIBSSH_FOUND; default: pkg-config)")
    args = ap.parse_args()
    libssh = None if args.libssh is None else bool(args.libssh)
    tree = buildtree.find(args.build)
    #  The build tree's engine stands in when none is installed.
    CODE_RUNNERS["ECCE-QM"]["binaries"][1] = os.path.join(tree, "src", "qm", "ecce-qm")

    failures = 0
    for fixture, code, atoms, expected in CASES:
        label = "%s [%s]" % (fixture, code)
        if atoms:
            label += " n=%d" % atoms
        rc, findings = run(fixture, code, atoms)
        got = set((level, check) for level, check, _ in findings)
        problems = []

        for want in expected:
            if want not in got:
                problems.append("expected %s|%s and did not get it"
                                % want)

        #  An unexpected BAD is the failure mode that matters most.
        for level, check in got:
            if level == "BAD" and (level, check) not in expected:
                problems.append("raised a false alarm: BAD|%s" % check)

        #  Exit status has to agree with what it printed, because the
        #  caller lights the traffic light from one and shows the other.
        anyBad = any(level == "BAD" for level, _ in got)
        if anyBad != (rc == 1):
            problems.append("exit status %d does not match its findings"
                            % rc)

        #  The dialog's lower pane marks only lines a finding points at, so a
        #  GOOD check at line 0 is counted in the summary but invisible
        #  there (CP2K and QE once showed one "+" for eleven checks).
        if code in ("CP2K", "QuantumESPRESSO"):
            out = subprocess.run([sys.executable, CHECKER, "-f", os.path.join(FIXTURES, fixture),
                                  "-c", code, "-a", str(atoms)],
                                 capture_output=True, text=True).stdout
            for row in out.splitlines():
                level, line, check, _ = (row.split("|", 3) + ["", "", "", ""])[:4]
                if level == "GOOD" and line == "0" and check not in ("file", "readable"):
                    problems.append("GOOD|%s marks no line in the deck" % check)

        if problems:
            failures += 1
            print("FAIL  %s" % label)
            for problem in problems:
                print("        %s" % problem)
            for level, check, message in findings:
                print("      %-7s %-10s %s" % (level, check, message))
        else:
            print("ok    %s" % label)
            if args.verbose:
                for level, check, message in findings:
                    print("      %-7s %-10s %s" % (level, check, message))

    #  The shipped Quantum ESPRESSO examples are what a course copies: no
    #  advice on any of them.
    decks = []
    for folder, _dirs, names in os.walk(os.path.join(ROOT, os.pardir, "data", "client", "examples")):
        decks += [os.path.join(folder, n) for n in names if n.endswith(".pwin")]
    warned = []
    for deck in sorted(decks):
        warned += ["%s: %s|%s %s" % ((os.path.basename(deck),) + f)
                   for f in run(deck, "QuantumESPRESSO", None)[1] if f[0] != "GOOD"]
    if warned or len(decks) < 18:
        failures += 1
        print("FAIL  %d Quantum ESPRESSO examples without a warning" % len(decks))
        for w in warned:
            print("        %s" % w)
    else:
        print("ok    %d Quantum ESPRESSO examples without a warning" % len(decks))

    #  The vocabulary must match the generators it was harvested from,
    #  or it silently rots: a functional added to a dialog would start
    #  showing up amber on every deck that used it.
    build = os.path.join(ROOT, os.pardir, "tools", "verify",
                         "build_vocabulary.py")
    if os.path.exists(build):
        p = subprocess.run([sys.executable, build, "--check"],
                           capture_output=True, text=True)
        if p.returncode == 0:
            print("ok    the keyword vocabulary matches the generators")
        else:
            print("FAIL  the keyword vocabulary is out of date")
            print(p.stdout.strip())
            print("      run tools/verify/build_vocabulary.py")
            failures += 1

    #  Every deck ECCE has generated should be recognised in full.
    #  This is the completeness test, and it is free: the vocabulary
    #  is harvested from the generators, so anything ECCE wrote must
    #  be in it. A gap shows up here as amber on a deck nobody edited.
    amber = 0
    for fixture, code, _atoms, expected in CASES:
        if ("UNSURE", "keywords") in expected:
            continue
        if not any(fixture.startswith(prefix)
                   for prefix in ("g16-water", "g16-gen-basis",
                                  "g16-ozone", "g16-ethene", "orca-ethane",
                                  "mopac-methane")):
            continue
        _rc, findings = run(fixture, code, 0)
        for level, check, message in findings:
            if level == "UNSURE" and check == "keywords":
                print("FAIL  %s: ECCE generated this deck, and the "
                      "vocabulary does not recognise it all" % fixture)
                print("        %s" % message)
                amber += 1
    if amber:
        failures += amber
    else:
        print("ok    every word in the ECCE-generated fixtures is known")

    failures += generated_orca_decks()
    failures += generator_warnings()
    failures += compatibility_checks()

    failures += standin_checks()

    ran, codeFailures, codesChecked, notRun = codes_agreement(args.verbose)
    for code in sorted(notRun):
        print("SKIP  %s could not be run on %d of its decks" % (code, notRun[code]))
    if not ran:
        print("SKIP  decks against the codes themselves "
              "(no installed code judged any deck)")
    elif codeFailures:
        print("      %d decks were judged by the codes themselves" % codesChecked)
        failures += codeFailures
    else:
        print("ok    %d decks agree with the codes themselves"
              % codesChecked)

    ran, oracleFailures, checked = testrt_agreement(args.verbose)
    if not ran:
        print("SKIP  route cards against Gaussian's own parser "
              "(no testrt on this machine)")
    elif oracleFailures:
        failures += oracleFailures
    else:
        print("ok    %d route cards agree with Gaussian's own parser"
              % checked)

    ran, ok, reason = dialog_smoke(args.verbose, tree, libssh)
    if not ran:
        print("SKIP  report dialog construction (%s)" % reason)
    elif ok:
        print("ok    report dialog construction")
    else:
        print("FAIL  report dialog construction (%s)" % reason)
        failures += 1

    print()
    print("%d of %d cases failed." % (failures, len(CASES) + (1 if ran else 0)))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
