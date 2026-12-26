#!/usr/bin/env python3
"""CP2K with PBE0 and HSE06 (#589): the inputs of ai.cp2k, without CP2K data.

The library files are header lines written here, so the stored inputs of
expected/ are the same on every machine.  Where CP2K is installed, each input
(and its PBE copy, as the job script makes it) is also read by `cp2k --check`
with the real library.  --update writes the stored inputs again.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_tests as r   # noqa: E402

EXPECTED = os.path.join(HERE, "expected")
SWITCH = "@SET ECCE_PBE_START 0"
Q = {"H": 1, "O": 6, "Si": 4, "Na": 9, "Al": 3}


def library(where):
    """Every element has potential and basis; Na has no auxiliary basis with
    its 9 electrons, only one with 1."""
    def put(name, rows):
        with open(os.path.join(where, name), "w") as f:
            f.write("# headers only\n" + "".join("%s\n 1\n" % row for row in rows))
    put("GTH_POTENTIALS", ["%s GTH-PBE-q%d GTH-PBE" % e for e in Q.items()])
    put("BASIS_MOLOPT", ["%s %s-MOLOPT-SR-GTH %s-MOLOPT-SR-GTH-q%d" % (el, z, z, q)
                         for el, q in Q.items() for z in ("DZVP", "TZVP")])
    put("BASIS_ADMM_UZH", ["%s admm-%s-q%d" % (el, z, 1 if el == "Na" else q)
                           for el, q in Q.items() for z in ("dz", "dzp", "tzp")])


def cube(a):
    return ["%s 0.0 0.0" % a, "0.0 %s 0.0" % a, "0.0 0.0 %s" % a]


WATER = [("O", 5.0, 5.0, 5.0), ("H", 5.7572, 5.5865, 5.0), ("H", 4.2428, 5.5865, 5.0)]
SI8 = [("Si", 5.431 * x, 5.431 * y, 5.431 * z) for x, y, z in
       ((0, 0, 0), (0, .5, .5), (.5, 0, .5), (.5, .5, 0),
        (.25, .25, .25), (.25, .75, .75), (.75, .25, .75), (.75, .75, .25))]
BOX = dict(title="water", lattice=cube(10.0), atoms=WATER)
SI = dict(title="si8", lattice=cube(5.431), atoms=SI8)
SALT = dict(title="na", lattice=cube(12.0), atoms=[("Na", 1.0, 1.0, 1.0)] + WATER)
METAL = dict(title="al", lattice=cube(4.05), atoms=[("Al", 0.0, 0.0, 0.0)])
# Rhombohedral cell, 7 angstrom edges at 60 degrees: 5.72 between the faces.
SKEW = dict(title="skew", lattice=["0.0 4.9497 4.9497", "4.9497 0.0 4.9497", "4.9497 4.9497 0.0"],
            atoms=[("Si", 0.0, 0.0, 0.0), ("Si", 2.4749, 2.4749, 2.4749)])
K = "ES.Theory.GPW."
PBE0, HSE = [K + "Functional: PBE0"], [K + "Functional: HSE06"]
DIAG = [K + "UseOT: FALSE"]


def main():
    lib = tempfile.mkdtemp(prefix="ecce-cp2khyb-")
    library(lib)

    def deck(system, params, runtype="Energy", files=None):
        text, err, rc = r.deck(system, runtype, list(params) + [K + "LibraryDir: " + lib], files=files)
        return text.replace(lib + "/", ""), err.replace(lib, "LIB"), rc

    stored = {}

    def golden(name, *args, **kw):
        text, err, rc = deck(*args, **kw)
        path = os.path.join(EXPECTED, name + ".cp2kin")
        if "--update" in sys.argv:
            open(path, "w").write(text)
        r.check(rc == 0 and text == open(path).read(), "%s is the stored input" % name)
        level = [f for f in r.verify(text) if f[0] == "BAD"]
        r.check(not level, "%s: the input checker finds nothing wrong %s" % (name, level or ""))
        stored[name] = text
        return text, err

    try:
        text, err = golden("water-pbe0", BOX, PBE0)
        r.check("CUTOFF_RADIUS [angstrom] 4.9500" in text and not err,
                "PBE0: the automatic radius is below half of 10 angstrom, no warning (%s)" % err.strip())
        own, _, _ = deck(BOX, PBE0 + [K + "EpsSchwarz: 1e-07"])
        r.check("EPS_SCHWARZ 1.0E-6" in text and "EPS_SCHWARZ 1e-07" in own,
                "Schwarz screening: 1.0E-6, and a value of the calculation is kept")
        text, err = golden("water-pbe0-noadmm", BOX, PBE0 + [K + "UseADMM: FALSE", K + "StartFromPBE: FALSE"])
        r.check("ADMM" not in text and "AUX_FIT" not in text and "@" not in text,
                "without ADMM and without the PBE start neither is in the input")
        text, err = golden("si8-hse06", SI, HSE + DIAG + [K + "PrintHomoLumoGap: TRUE", K + "ExchangeMemory: 1.5"],
                           runtype="Geometry")
        r.check("MAX_MEMORY 1536" in text, "1.5 GB is 1536 MiB")
        r.check(all("PURIFICATION_METHOD NONE" in t for t in (text, stored["water-pbe0"])),
                "OT and diagonalisation have the same ADMM form, so the same energy")
        r.check("5.43 angstrom" in err and "Gamma" in err, "a small cell is warned about")
        text, err = golden("na-water-hse06-d3", SALT, HSE + [K + "BasisLevel: TZVP-MOLOPT-SR-GTH",
                           K + "Dispersion: DFT-D3 (Becke-Johnson damping)"])
        r.check("BASIS_SET AUX_FIT TZVP-MOLOPT-SR-GTH-q9" in text and "no auxiliary basis for Na " in err,
                "an element without an auxiliary basis is warned about and keeps its orbital basis")
        r.check("REFERENCE_FUNCTIONAL HSE06" in text, "DFT-D3 has the hybrid's parameters")

        text, err, rc = deck(BOX, PBE0 + [K + "CoulombCutoff: 5.5"])
        r.check(rc == 0 and "CUTOFF_RADIUS [angstrom] 5.5000" in text and "not below half" in err,
                "a radius beyond half the cell is written with a warning")
        text, err, rc = deck(SKEW, PBE0)
        radius = float(re.search(r"CUTOFF_RADIUS \[angstrom\] (\S+)", text).group(1))
        r.check(2.8 < radius < 5.7155 / 2, "a skewed cell goes by the distance of its faces (%s)" % radius)
        text, err, rc = deck(METAL, HSE + DIAG + [K + "SmearTemperature: 300"])
        r.check(rc == 0 and "looks like a metal" in err, "a metal is warned about")
        text, err, rc = deck(BOX, PBE0 + [K + "ADMMBasisFile: NOT_THERE"])
        r.check(rc == 0 and "cannot be read here" in err and "AUX_FIT admm-dzp-q6" in text,
                "an auxiliary file that cannot be read is warned about")
        text, err, rc = deck(BOX, PBE0 + ["ES.Theory.SCF.OrbitalGuessFile: guess.wfnin"])
        r.check(SWITCH not in text and "WFN_RESTART_FILE_NAME guess.wfnin" in text,
                "chosen starting orbitals replace the PBE run")
        text, err, rc = deck(BOX, PBE0, "Transition State (NEB)", {"neb_product.xyz": r.xyz(WATER, 0.1)})
        r.check(rc == 0 and SWITCH not in text and "&HF" in text, "a band has no PBE run")
        text, err, rc = deck(BOX, [K + "UseADMM: TRUE", K + "StartFromPBE: TRUE"])
        r.check("&HF" not in text and "AUX_FIT" not in text and "@" not in text and not err,
                "PBE is untouched by the hybrid settings")
        if os.path.isdir(r.LIB) and shutil.which("cp2k.psmp"):
            for name, text in stored.items():
                for copy in (text, text.replace(SWITCH, SWITCH[:-1] + "1")):
                    out = check_input(lib, copy)
                    r.check("SUCCESS" in out, "cp2k --check reads %s %s" % (name, "" if "SUCCESS" in out else out[-600:]))
        else:
            print("  CP2K is not installed: its own reading of the inputs is skipped")
    finally:
        shutil.rmtree(lib, ignore_errors=True)
    print("FAILED: %s" % "; ".join(r.failures) if r.failures else "PASSED")
    return 1 if r.failures else 0


def check_input(work, text):
    path = os.path.join(work, "check.inp")
    open(path, "w").write(text)
    p = subprocess.run(["cp2k.psmp", "--check", path], cwd=work, capture_output=True, text=True,
                       env=dict(os.environ, OMP_NUM_THREADS="1"))
    return p.stdout + p.stderr


if __name__ == "__main__":
    sys.exit(main())
