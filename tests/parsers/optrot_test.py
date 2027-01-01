#!/usr/bin/env python3
"""Optical rotation (#878): Gaussian 16's specific rotation [alpha] per
wavelength read into OPTROT, and the Polarizability option that asks for it
at the sodium D line."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
PARSERS = os.path.join(ROOT, "scripts", "parsers")
FIXTURES = os.path.join(HERE, "fixtures", "gaussian-16")
FIXTURE = os.path.join(FIXTURES, "methyloxirane_optrot_r.log")
MIRROR = os.path.join(FIXTURES, "methyloxirane_optrot_s.log")
STATIC = (" w=    0.000000 a.u., Optical Rotation Beta=      0.0000 au.\n"
          " Molar Mass =     18.0152 grams/mole, [Alpha]D (static) =        0.00 deg.\n")


def read(text):
    out = subprocess.run([sys.executable, os.path.join(PARSERS, "gaussian-16.optrot"), ".", "Polarizability"],
                         input=text.encode(), capture_output=True, check=True).stdout.decode()
    m = re.search(r"key: OPTROT\nsize:\n(\d+) (\d+)\nrowlabels:\n(.*)\ncolumnlabels:\n(.*)\n"
                  r"values:\n(.*)\nunits:\n(\S+)\nEND\n", out)
    return m and dict(size=(int(m[1]), int(m[2])), rows=m[3].split(), columns=m[4].split(),
                      values=m[5].split(), units=m[6])


class Parser(unittest.TestCase):
    def test_wavelengths(self):
        with open(FIXTURE) as f:
            r = read(f.read())
        self.assertIsNotNone(r)
        self.assertEqual(r["size"], (2, 1))
        self.assertEqual(r["rows"], ["589.3nm", "355nm"])
        self.assertEqual(r["values"], ["32.30", "40.88"])
        self.assertEqual(r["units"], "deg*mL/(dm*g)")

    def test_mirror_image_flips_sign(self):
        with open(MIRROR) as f:
            r = read(f.read())
        self.assertEqual(r["rows"], ["589.3nm", "355nm"])
        self.assertEqual(r["values"], ["-32.30", "-40.88"])

    def test_last_job_step_only(self):
        # A second job step prints the same wavelengths again; the last is kept.
        with open(FIXTURE) as f:
            first = f.read()
        with open(MIRROR) as f:
            second = f.read()
        self.assertEqual(read(first + second)["values"], ["-32.30", "-40.88"])

    def test_static(self):
        r = read(STATIC)
        self.assertEqual(r["rows"], ["static"])
        self.assertEqual(r["values"], ["0.00"])

    def test_whole_nanometres(self):
        line = " Molar Mass =     58.0798 grams/mole, [Alpha] ( 5000.0 A) =       12.50 deg.\n"
        self.assertEqual(read(line)["rows"], ["500nm"])

    def test_nothing(self):
        self.assertIsNone(read(" SCF Done:  E(RB3LYP) =  -193.166921935\n"))


class Registration(unittest.TestCase):
    def test_desc_and_registry(self):
        with open(os.path.join(PARSERS, "gaussian-16.desc")) as f:
            self.assertIn("[OPTROT]\nScript=gaussian-16.optrot\n", f.read())
        with open(os.path.join(ROOT, "data", "client", "config", "properties")) as f:
            self.assertRegex(f.read(), r"\tOPTROT\t")
        with open(os.path.join(ROOT, "data", "client", "config", "PropertyPanelDescriptor.xml")) as f:
            self.assertIn('<property name="OPTROT"/>', f.read())

    def test_table_names_the_wavelength(self):
        # TablePanel hides row labels; the wavelength needs a column of its own.
        with open(os.path.join(ROOT, "src", "apps", "builder", "TablePanel.C")) as f:
            self.assertRegex(f.read(), r'"OPTROT"\s*,\s*"Wavelength"')


H2O = ("# frag\nnum_atoms: 3\ntitle: h2o\natom_info: symbol\natom_list:\n"
       "O 0.0 0.0 0.117\nH 0.0 0.757 -0.467\nH 0.0 -0.757 -0.467\n")


def deck(extra, work, solvent=""):
    shutil.copy(os.path.join(PARSERS, "g16.tpl"), os.path.join(work, "t.tpl"))
    with open(os.path.join(work, "w.frag"), "w") as f:
        f.write(H2O)
    with open(os.path.join(work, "w.basis"), "w") as f:
        f.write("useRouteCard 6-31G(d)\n")
    with open(os.path.join(work, "w.param"), "w") as f:
        f.write("Category: DFT\nTheory: RDFT\nRunType: Polarizability\nCharge: 0\n"
                "ChemSys.Multiplicity: 1\nES.Theory.DFT.XCFunctionals: B3LYP (hybrid)\n"
                "ES.Runtype.Polar.Method: Analytic Polariz. + Hyperpol.\n" + solvent + extra)
    p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.gauss16"),
                        "-p", "-f", "-b", "-c", "-n", "w", "-t", "t.tpl"],
                       cwd=work, env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError(p.stderr)
    with open(os.path.join(work, "t.tpl")) as f:
        return f.read()


class Input(unittest.TestCase):
    def setUp(self):
        self.work = tempfile.mkdtemp(prefix="optrot-")

    def tearDown(self):
        shutil.rmtree(self.work)

    def route(self, text):
        return " ".join(l for l in text.split("\n\n")[0].split("\n") if not l.startswith("%"))

    def test_sodium_d_line(self):
        d = deck("ES.Runtype.Polar.OptRot: 1\n", self.work)
        r = self.route(d)
        self.assertRegex(r, r"Polar=?\(\s*OptRot\b")
        self.assertRegex(r, r"(?i)\bCPHF=RdFreq\b")
        # The wavelength is a section of its own after the geometry.
        self.assertRegex(d, r"\n\n589\.3nm\n")

    def test_before_a_read_solvent(self):
        d = deck("ES.Runtype.Polar.OptRot: 1\n", self.work,
                 "ES.Theory.SCF.UseSCRF: 1\nES.Theory.SCF.Solvent: Custom\n"
                 "ES.Theory.SCF.Dielectric: 10.0\nES.Theory.SCF.RefractiveIndex: 1.5\n")
        self.assertRegex(d, r"\n\n589\.3nm\n\nEps=10\.0\n")

    def test_off(self):
        d = deck("", self.work)
        self.assertNotIn("OptRot", d)
        self.assertNotIn("RdFreq", d)
        self.assertNotIn("589.3nm", d)


if __name__ == "__main__":
    unittest.main()
