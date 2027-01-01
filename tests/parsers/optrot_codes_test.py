#!/usr/bin/env python3
"""Optical rotation (#878) from Psi4 and NWChem: the specific rotation [alpha]
per wavelength read into OPTROT, with the gauge in the column name, and the
settings that ask for it. Psi4: CC2, length and modified velocity gauge, as
printed. NWChem: beta of one wavelength, [alpha] = 1.343e-4 beta nu^2 / M."""
import base64
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from eccejobmonitor_sim import parse_parser_output, read_desc, replay, run_parser  # noqa: E402

ROOT = os.path.join(HERE, "..", "..")
PARSERS = os.path.join(ROOT, "scripts", "parsers")
CHIRO = os.path.join(HERE, "fixtures", "chiroptical")
PSI4 = os.path.join(ROOT, "packs", "Psi4", "parsers")


def records(text):
    return {r["key"]: r["flat"] for r in parse_parser_output(text)}


def psi4_blocks(path):
    """The keys of every block psi4.desc delivers from one output, as ECCE's
    job monitor reads it: one block at a time."""
    found, result = {}, replay(read_desc(os.path.join(PSI4, "psi4.desc")), path)
    for block in result.blocks:
        if block.delivered:
            out, err, rc = run_parser(PSI4, block.entry, block, (".", "Property", "CC", "RCC2", "0"))
            found.update(records(out))
    return result, found


class Psi4Parser(unittest.TestCase):
    def test_wavelengths_and_gauges(self):
        result, found = psi4_blocks(os.path.join(CHIRO, "psi4_methyloxirane_optrot_r.out"))
        self.assertIsNone(result.runaway)
        r = found["OPTROT"]
        self.assertEqual(r["size"], "2 2")
        self.assertEqual(r["rowlabels"], "589.3nm 355nm")
        self.assertEqual(r["columnlabels"], "[alpha](length) [alpha](MVG)")
        self.assertEqual(r["values"], "-25.26 6.35 -140.88 -50.54")
        self.assertEqual(r["units"], "deg*mL/(dm*g)")

    def test_mirror_image_flips_sign(self):
        _, found = psi4_blocks(os.path.join(CHIRO, "psi4_methyloxirane_optrot_s.out"))
        self.assertEqual(found["OPTROT"]["values"], "25.26 -6.35 140.88 50.54")

    def test_energy_line_of_an_ecce_run_still_read(self):
        # ai.psi4 prints a line after the rotation, then the energy; the
        # rotation's block must close before the energy's line begins its own.
        with open(os.path.join(CHIRO, "psi4_methyloxirane_optrot_r.out")) as f:
            text = f.read()
        mark = "    Psi4 stopped on:"
        text = text.replace(mark, "\nECCE optical rotation done\n\nECCE total energy = -192.9876543210\n\n" + mark, 1)
        work = tempfile.mkdtemp(prefix="optrot-")
        try:
            path = os.path.join(work, "psi4.psi4out")
            with open(path, "w") as f:
                f.write(text)
            result, found = psi4_blocks(path)
        finally:
            shutil.rmtree(work)
        self.assertIsNone(result.runaway)
        self.assertEqual(found["TE"]["values"], "-192.9876543210")
        self.assertEqual(found["OPTROT"]["values"], "-25.26 6.35 -140.88 -50.54")

    def test_one_gauge(self):
        # gauge length: no modified velocity block, one column.
        with open(os.path.join(CHIRO, "psi4_methyloxirane_optrot_r.out")) as f:
            lines = f.readlines()
        start = next(i for i, line in enumerate(lines) if "ROTATION" in line)
        keep, skip = [], False
        for line in lines[start:]:
            if "Optical Rotation Tensor (" in line:
                skip = "(Length Gauge)" not in line
            elif "Computing" in line:
                skip = False
            if not skip:
                keep.append(line)
        out = subprocess.run([sys.executable, os.path.join(PSI4, "psi4.results")], input="".join(keep),
                             capture_output=True, text=True, check=True).stdout
        r = records(out)["OPTROT"]
        self.assertEqual(r["columnlabels"], "[alpha](length)")
        self.assertEqual(r["values"], "-25.26 -140.88")


def nwchem(name):
    with open(os.path.join(CHIRO, name), "rb") as f:
        out = subprocess.run([sys.executable, os.path.join(PARSERS, "nwchem.thermo"), ".", "Property"],
                             input=f.read(), capture_output=True, check=True).stdout.decode()
    return records(out).get("OPTROT")


class NWChemParser(unittest.TestCase):
    # beta (au) at 589.3 nm, omega = 0.0773183 au, nu = 16969.4 cm-1,
    # M = 58.0798 g/mol: [alpha] = 1.343e-4 * beta * nu^2 / M.
    def test_length_gauge(self):
        r = nwchem("nwchem_methyloxirane_optrot_r_len.nwout")     # beta = 0.02036
        self.assertEqual(r["size"], "1 1")
        self.assertEqual(r["rowlabels"], "589.3nm")
        self.assertEqual(r["columnlabels"], "[alpha](length)")
        self.assertEqual(r["values"], "13.56")
        self.assertEqual(r["units"], "deg*mL/(dm*g)")

    def test_giao(self):
        r = nwchem("nwchem_methyloxirane_optrot_r_giao.nwout")    # beta = 0.04190
        self.assertEqual(r["columnlabels"], "[alpha](length,GIAO)")
        self.assertEqual(r["values"], "27.90")

    def test_modified_velocity(self):
        r = nwchem("nwchem_methyloxirane_optrot_r_mvg.nwout")     # beta = -0.00308
        self.assertEqual(r["columnlabels"], "[alpha](MVG)")
        self.assertEqual(r["values"], "-2.05")

    def test_mirror_images_flip_sign(self):
        for gauge, value in (("len", "-13.56"), ("giao", "-27.90"), ("mvg", "2.05")):
            self.assertEqual(nwchem("nwchem_methyloxirane_optrot_s_%s.nwout" % gauge)["values"], value, gauge)

    def test_registered(self):
        with open(os.path.join(PARSERS, "nwchem.desc")) as f:
            self.assertRegex(f.read(), r"\[OPTROT\]\nScript=nwchem\.thermo\nFile=")

    def test_nothing_without_rotation(self):
        self.assertIsNone(nwchem("../nwchem/h2o_cosmo.nwout"))


PSI4_WATER = "O 0.0 0.0 0.1173\nH 0.0 0.7572 -0.4692\nH 0.0 -0.7572 -0.4692\n"


def psi4_deck(work, runtype="Property", **settings):
    values = dict({"title": "test", "Charge": "0", "Category": "CC", "Theory": "RCC2", "RunType": runtype,
                   "ES.ChemSys.Multiplicity": "1"}, **settings)
    with open(os.path.join(work, "c.param"), "w") as f:
        f.write("".join("%s: %s\n" % v for v in values.items()))
    with open(os.path.join(work, "c.frag"), "w") as f:
        f.write("title: test\nnum_atoms: 3\natom_info: symbol cart\natom_list:\n" + PSI4_WATER)
    with open(os.path.join(work, "c.basis"), "w") as f:
        f.write("library aug-cc-pvdz\n")
    shutil.copy(os.path.join(PSI4, "psi4.tpl"), os.path.join(work, "c.psi4in"))
    p = subprocess.run([sys.executable, os.path.join(PSI4, "ai.psi4"), "-p", "-f", "-b", "-n", "c", "-t", "c.psi4in"],
                       cwd=work, env=dict(os.environ, PYTHONPATH=PARSERS), capture_output=True, text=True)
    with open(os.path.join(work, "c.psi4in")) as f:
        return p.returncode, p.stdout + p.stderr, f.read()


class Psi4Input(unittest.TestCase):
    def setUp(self):
        self.work = tempfile.mkdtemp(prefix="optrot-")

    def tearDown(self):
        shutil.rmtree(self.work)

    def test_rotation(self):
        rc, out, d = psi4_deck(self.work, **{"ES.Runtype.Polar.OptRotWavelengths": "589.3 355"})
        self.assertEqual(rc, 0, out)
        self.assertIn("properties('cc2', properties=['rotation'], return_wfn=True)", d)
        self.assertIn("gauge both\n", d)
        self.assertIn("omega [589.3, 355, nm]\n", d)
        self.assertIn("scf_type pk\n", d)
        self.assertIn("freeze_core true\n", d)
        # The line that closes the block psi4.desc reads comes before the energy.
        self.assertLess(d.index("ECCE optical rotation done"), d.index("ECCE total energy"))

    def test_sodium_d_line_and_gauge(self):
        rc, out, d = psi4_deck(self.work, **{"ES.Runtype.Polar.OptRotGauge": "Modified velocity"})
        self.assertIn("omega [589.3, nm]\n", d)
        self.assertIn("gauge velocity\n", d)

    def test_energy_only(self):
        rc, out, d = psi4_deck(self.work, runtype="Energy")
        self.assertEqual(rc, 0, out)
        self.assertIn("energy('cc2', return_wfn=True)", d)
        self.assertNotIn("rotation", d)
        self.assertNotIn("omega", d)

    def test_bad_wavelength(self):
        rc, out, d = psi4_deck(self.work, **{"ES.Runtype.Polar.OptRotWavelengths": "sodium"})
        self.assertNotEqual(rc, 0)
        self.assertIn("wavelengths", out)

    def test_offered(self):
        with open(os.path.join(ROOT, "packs", "Psi4", "cap", "Psi4.edml")) as f:
            self.assertRegex(f.read(), r'<Theory category="CC" name="RCC2">\s*<runtype>Energy</runtype>\s*'
                                       r'<runtype>Property</runtype>')
        with open(os.path.join(ROOT, "packs", "Psi4", "codereg", "psi4runtype.dlg")) as f:
            text = f.read()
        for name in ("OptRot", "OptRotWavelengths", "OptRotGauge"):
            self.assertIn("name=ES.Runtype.Polar.%s " % name, text)


def nwchem_deck(work, **settings):
    """ai.nwchem on the water RHF Property run of the generator corpus, with settings added."""
    with open(os.path.join(HERE, "fixtures", "ai-nwchem.json")) as f:
        case = next(c for c in json.load(f) if c["name"] == "task-SCF-RHF-Property")
    for name, data in case["files"].items():
        data = base64.b64decode(data)
        if name == "x.param":
            data += "".join("%s: %s\n" % v for v in settings.items()).encode()
        with open(os.path.join(work, name), "wb") as f:
            f.write(data)
    p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.nwchem")] + case["args"], cwd=work,
                       env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True, text=True)
    with open(os.path.join(work, "deck.tpl")) as f:
        return p.returncode, p.stdout + p.stderr, f.read()


class NWChemInput(unittest.TestCase):
    def setUp(self):
        self.work = tempfile.mkdtemp(prefix="optrot-")

    def tearDown(self):
        shutil.rmtree(self.work)

    def block(self, **settings):
        rc, out, d = nwchem_deck(self.work, **settings)
        self.assertEqual(rc, 0, out)
        m = re.search(r"\nproperty\n(.*?)end\n", d, re.S)
        return m[1] if m else ""

    def test_giao_by_default(self):
        b = self.block(**{"ES.Runtype.Polar.OptRot": "1"})
        self.assertIn("  response 1 0.0773178\n  orbeta\n  giao\n", b)

    def test_length_and_velocity(self):
        b = self.block(**{"ES.Runtype.Polar.OptRot": "1", "ES.Runtype.Polar.OptRotGauge": "Length",
                             "ES.Runtype.Polar.OptRotWavelength": "355"})
        self.assertIn("  response 1 0.1283475\n  orbeta\n", b)
        self.assertNotIn("giao", b)
        b = self.block(**{"ES.Runtype.Polar.OptRot": "1", "ES.Runtype.Polar.OptRotGauge": "Modified velocity"})
        self.assertIn("  response 1 0.0773178\n  velocity\n", b)
        self.assertNotIn("orbeta", b)

    def test_off(self):
        self.assertNotIn("response", self.block())


if __name__ == "__main__":
    unittest.main()
