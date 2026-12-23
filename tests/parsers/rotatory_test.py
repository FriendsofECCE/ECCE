#!/usr/bin/env python3
"""Rotatory strengths (#878): the readers against each code's own table, and
the two enantiomers of methyloxirane with opposite signs."""
import os
import re
import subprocess
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
PARSERS = os.path.join(HERE, "..", "..", "scripts", "parsers")
FIXTURES = os.path.join(HERE, "fixtures", "chiroptical")


def read(script, text):
    out = subprocess.run([sys.executable, os.path.join(PARSERS, script), ".", ""],
                         input=text.encode(), capture_output=True, check=True).stdout.decode()
    return {m[1]: (m[2].split(), m[3]) for m in re.finditer(
        r"key: (\w+)\n.*?values:\n(.*?)\n(?:units:\n(\S+)\n)?END", out, re.S)}


def fixture(name):
    with open(os.path.join(FIXTURES, name)) as f:
        return f.read()


class Rotatory(unittest.TestCase):
    def pair(self, script, name, rows):
        both = [read(script, fixture(name % hand)) for hand in "rs"]
        for key in ("EXCIROTLEN", "EXCIROTVEL"):
            r, s = ([float(v) for v in b[key][0]] for b in both)
            self.assertEqual(both[0][key][1], "10^-40cgs")
            self.assertEqual(len(r), rows)
            self.assertGreater(max(map(abs, r)), 10)
            for a, b in zip(r, s):
                self.assertAlmostEqual(a, -b, delta=0.05)
        return both[0]

    def test_orca(self):
        r = self.pair("orca.excited", "orca_methyloxirane_%s.out", 8)
        self.assertEqual(r["EXCIROTLEN"][0][:2], ["-17.48589", "-18.05430"])
        self.assertEqual(r["EXCIROTVEL"][0][:2], ["-14.78904", "-19.69272"])
        self.assertEqual(len(r["EXCIENERGY"][0]), 8)
        # The velocity table must not replace the length form's f.
        rows = re.findall(r"^\s*0-1A\s+->\s+\d-1A(?:\s+\S+){3}\s+(\S+)",
                          fixture("orca_methyloxirane_r.out").split("VELOCITY")[0], re.M)
        self.assertEqual(r["EXCIOSC"][0], rows)

    def test_orca_other_multiplicity(self):
        # A triplet between the singlets takes a 0, so the rows stay aligned.
        text = fixture("orca_methyloxirane_r.out")
        line = re.search(r"^STATE\s+1:.*\n", text, re.M)[0]
        text = text.replace(line, line.replace("Mult 1", "Mult 3") + line, 1)
        r = read("orca.excited", text)
        self.assertEqual(r["EXCIROTVEL"][0][:2], ["0.0", "-14.78904"])
        self.assertEqual(len(r["EXCIROTVEL"][0]), len(r["EXCIENERGY"][0]))

    def test_gaussian_td(self):
        r = self.pair("gaussian-16.rotatory", "g16_methyloxirane_td_%s.log", 8)
        self.assertEqual(r["EXCIROTVEL"][0][0], "-2.2421")
        self.assertEqual(r["EXCIROTLEN"][0][0], "-1.1051")

    def test_gaussian_vcd(self):
        r, s = (read("gaussian-16.vib", fixture(f"g16_methyloxirane_vcd_{h}.log")) for h in "rs")
        self.assertEqual(r["VIBROT"][1], "10^-44cgs")
        self.assertEqual(r["VIBROT"][0][:3], ["3.8299", "-12.3648", "-2.2823"])
        self.assertEqual(len(r["VIBROT"][0]), len(r["VIBFREQ"][0]))
        for a, b in zip(r["VIBROT"][0], s["VIBROT"][0]):
            self.assertAlmostEqual(float(a), -float(b), delta=0.1)


if __name__ == "__main__":
    unittest.main()
