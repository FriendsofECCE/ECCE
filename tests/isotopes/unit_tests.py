#!/usr/bin/env python3
"""scripts/ecce_isotopes.py (#1225): the engine against brute force, binomial
and nominal-mass calculations, published ratios and the program's own tables."""
import importlib.util
import itertools
import json
import math
import os
import subprocess
import sys
import tempfile
import unittest

here = os.path.dirname(os.path.realpath(__file__))
root = os.path.join(here, "..", "..")
script = os.path.join(root, "scripts", "ecce_isotopes.py")
spec = importlib.util.spec_from_file_location("ecce_isotopes", script)
iso = importlib.util.module_from_spec(spec)
spec.loader.exec_module(iso)
TABLE = iso.load_table()


def brute(atoms):
    """Every isotopic composition atom by atom: {rounded mass: probability}."""
    lists = []
    for (s, a), n in atoms.items():
        d = iso.element_distribution(s, a, TABLE)
        lists += [d] * n
    out = {}
    for combo in itertools.product(*lists):
        m = sum(c[0] for c in combo)
        p = math.prod(c[1] for c in combo)
        k = round(m, 6)
        out[k] = out.get(k, 0.0) + p
    return out


def rel(d):
    top = max(d.values())
    return {k: 100.0 * v / top for k, v in d.items()}


class Engine(unittest.TestCase):
    def check_brute(self, formula):
        atoms, _ = iso.parse_formula(formula)
        want = rel(brute(atoms))
        got = rel({round(m, 6): p for m, p in iso.pattern(atoms, 0, 0, 0, exact=True)})
        want = {k: v for k, v in want.items() if v > 1e-5}
        got = {k: v for k, v in got.items() if v > 1e-5}
        self.assertEqual(sorted(want), sorted(got), formula)
        for k in want:
            self.assertAlmostEqual(want[k], got[k], delta=1e-7 * 100, msg=formula)

    def test_brute_force(self):
        for f in ("CH4", "CHCl3", "CCl4", "Br2", "SnCl4", "C2H5Br", "D2O"):
            self.check_brute(f)

    def test_c60_binomial(self):
        f = TABLE["C"][13][1]
        pk = [math.comb(60, k) * f ** k * (1 - f) ** (60 - k) for k in range(8)]
        peaks = iso.pattern({("C", None): 60}, 0, 10000, 0)
        top = max(p for _, p in peaks)
        for k in range(6):
            m, p = peaks[k]
            self.assertAlmostEqual(m, 720.0 + k * 1.003354835, delta=2e-3)
            self.assertAlmostEqual(100 * p / top, 100 * pk[k] / max(pk), delta=1e-4)
        self.assertAlmostEqual(100 * pk[1] / pk[0], 64.9, delta=0.1)

    def test_published_ratios(self):
        def ratios(formula, n):
            atoms, _ = iso.parse_formula(formula)
            peaks = iso.pattern(atoms, 0, 1000, 0.01)
            mono = peaks[0][0]
            nominal = {}
            for m, p in peaks:
                nominal[round(m - mono)] = nominal.get(round(m - mono), 0) + p
            top = max(nominal.values())
            return [100 * nominal.get(2 * i, 0) / top for i in range(n)]
        r = ratios("CHCl3", 4)           # M, M+2, M+4, M+6: 100 : 96 : 31 : 3.3
        for got, want in zip(r, (100, 96, 30.7, 3.3)):
            self.assertAlmostEqual(got, want, delta=1.2 + 0.04 * want)
        r = ratios("CCl4", 5)            # 77 : 100 : 48 : 10 : 1
        self.assertEqual(max(range(5), key=lambda i: r[i]), 1)
        for got, want in zip(r, (78, 100, 48, 10.3, 0.8)):
            self.assertAlmostEqual(got, want, delta=1.5)
        r = ratios("Br2", 3)             # 1 : 2 : 1
        self.assertAlmostEqual(r[0] / r[1], 0.514, delta=0.01)
        self.assertAlmostEqual(r[2] / r[1], 0.486, delta=0.01)

    def test_peptide_against_nominal_mass(self):
        formula = {"C": 224, "H": 346, "N": 60, "O": 66, "S": 2}   # about 5 kDa
        atoms = {(s, None): n for s, n in formula.items()}
        # independent: polynomial of nominal masses, atom by atom
        poly = [1.0]
        for s, n in formula.items():
            for _ in range(n):
                new = [0.0] * (len(poly) + 4)
                for i, c in enumerate(poly):
                    for a, (m, f) in TABLE[s].items():
                        if f > 0:
                            new[i + a - min(x for x, (_, g) in TABLE[s].items() if g > 0)] += c * f
                while new[-1] == 0:
                    new.pop()
                poly = new
        top = max(poly)
        peaks = iso.pattern(atoms, 0, 10000, 0)
        grouped = {}
        mono = peaks[0][0]
        for m, p in peaks:
            grouped[round(m - mono)] = grouped.get(round(m - mono), 0) + p
        gtop = max(grouped.values())
        for k in range(len(poly)):
            if poly[k] / top > 1e-4:
                self.assertAlmostEqual(100 * grouped.get(k, 0) / gtop,
                                       100 * poly[k] / top, delta=0.02)
        self.assertGreater(len(peaks), 10)

    def test_charge_and_adducts(self):
        me = iso.ELECTRON_MASS
        h = TABLE["H"][1][0]
        m = 12.0 + 4 * h
        r = iso.combine("CH4", adduct="H", min_percent=1e-3)
        self.assertEqual(r["charge"], 1)
        self.assertAlmostEqual(r["monoisotopic_mz"], m + h - me, places=6)
        r = iso.combine("CH4", adduct="-H")
        self.assertEqual(r["charge"], -1)
        self.assertAlmostEqual(r["monoisotopic_mz"], m - h + me, places=6)
        r = iso.combine("CH4", adduct="2H")
        self.assertEqual(r["charge"], 2)
        self.assertAlmostEqual(r["monoisotopic_mz"], (m + 2 * h - 2 * me) / 2, places=6)
        r = iso.combine("[W6O19]2-")
        self.assertEqual(r["charge"], -2)
        self.assertEqual(iso.combine("CH4", charge=1)["charge"], 1)
        self.assertAlmostEqual(iso.combine("CH4", adduct="Na")["monoisotopic_mz"],
                               m + TABLE["Na"][23][0] - me, places=6)

    def test_formula_syntax(self):
        a, _ = iso.parse_formula("Fe(CN)6")
        self.assertEqual(a, {("Fe", None): 1, ("C", None): 6, ("N", None): 6})
        a, z = iso.parse_formula("[Fe(CN)6]3-")
        self.assertEqual(z, -3)
        a, z = iso.parse_formula("Fe2Cl3+")
        self.assertEqual((z, a[("Cl", None)]), (1, 3))
        a, z = iso.parse_formula("CuSO4.5H2O")
        self.assertEqual(a[("H", None)], 10)
        a, _ = iso.parse_formula("C[13C]H4")
        self.assertEqual(a[("C", 13)], 1)
        a, _ = iso.parse_formula("13C2H6")
        self.assertEqual(a[("C", 13)], 2)
        a, _ = iso.parse_formula("CD3OD")
        self.assertEqual(a[("H", 2)], 4)
        for bad in ("", "Xx2", "C(H", "CH4)", "5"):
            with self.assertRaises(iso.IsotopeError):
                iso.parse_formula(bad)
        with self.assertRaises(iso.IsotopeError):
            iso.combine("CH4", adduct="-2H2O")
        with self.assertRaises(iso.IsotopeError):
            iso.combine("Tc")

    def test_named_isotope_shifts_pattern(self):
        r = iso.combine("[13C]H4")
        self.assertAlmostEqual(r["monoisotopic_mz"], 13.003354835 + 4 * 1.00782503207, places=5)

    def test_merging_by_resolution(self):
        low = iso.combine("CHCl3", resolution=500)["peaks"]
        high = iso.combine("CHCl3", resolution=0, min_percent=0.001)["peaks"]
        self.assertLess(len(low), len(high))
        self.assertAlmostEqual(sum(p["intensity"] for p in low),
                               sum(p["intensity"] for p in high), delta=0.05 * 100)

    def test_envelope_peak_height(self):
        r = iso.combine("CHCl3")
        env = iso.envelope(r["peaks"], 0.5)
        self.assertAlmostEqual(max(y for _, y in env), 100.0, places=6)


class Tables(unittest.TestCase):
    def test_masses_against_isotopes_txt(self):
        worst = 0.0
        with open(os.path.join(root, "data/client/config/Isotopes.txt")) as fh:
            lines = fh.readlines()
        for line in lines:
            f = line.split()
            if len(f) < 5:
                continue
            sym, a, m = f[1].split("-")[1], int(f[2]), float(f[4])
            if int(f[0]) > 100:     # Isotopes.txt has Hs 277 and Ds 281 with wrong masses
                continue
            worst = max(worst, abs(TABLE[sym][a][0] - m))
        self.assertLess(worst, 1e-3)

    def test_main_elements(self):
        want = {"C": {12: 98.93, 13: 1.07}, "Cl": {35: 75.76, 37: 24.24},
                "Br": {79: 50.69, 81: 49.31}, "H": {1: 99.9885, 2: 0.0115}}
        for s, d in want.items():
            for a, v in d.items():
                self.assertAlmostEqual(TABLE[s][a][1] * 100, v, places=3)
        for s, iss in TABLE.items():
            tot = sum(f for _, f in iss.values())
            self.assertTrue(abs(tot - 1) < 1e-9 or tot == 0, s)

    def test_against_periodictable(self):
        try:
            import periodictable as pt
        except ImportError:
            self.skipTest("python3-periodictable not installed")
        for s, iss in TABLE.items():
            for a, (m, f) in iss.items():
                self.assertAlmostEqual(m, pt.elements.symbol(s)[a].mass, places=7)


class Cli(unittest.TestCase):
    def run_cli(self, *args):
        return subprocess.run([sys.executable, script, *args], capture_output=True, text=True)

    def test_json_and_csv(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "p.csv")
            r = self.run_cli("CHCl3", "--json", "--fwhm", "0.3", "--csv", out)
            self.assertEqual(r.returncode, 0, r.stderr)
            j = json.loads(r.stdout)
            self.assertEqual(j["formula"], "CHCl3")
            self.assertEqual(len(j["envelope_mz"]), len(j["envelope_intensity"]))
            self.assertGreater(len(j["envelope_mz"]), 20)
            with open(out) as fh:
                lines = fh.read().splitlines()
            self.assertEqual(len(lines), len(j["peaks"]) + 1)

    def test_error(self):
        r = self.run_cli("Qq", "--json")
        self.assertEqual(r.returncode, 2)
        self.assertIn("error", json.loads(r.stdout))
        self.assertEqual(self.run_cli("Qq").returncode, 2)

    def test_text(self):
        r = self.run_cli("C6H12O6", "--adduct", "Na")
        self.assertIn("203.052", r.stdout)


if __name__ == "__main__":
    unittest.main()
