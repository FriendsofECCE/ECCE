"""Molecules (angstrom, not optimised) and calculations of the excited-state
test: every calculation asks for singlets and triplets."""
import math


def _butadiene():
    """s-trans, planar, inversion centre at the origin."""
    def at(p, r, deg):
        a = math.radians(deg)
        return (p[0] + r * math.cos(a), p[1] + r * math.sin(a))
    c2 = (0.73, 0.0)
    c1 = at(c2, 1.34, 56)
    half = [("C", c2), ("C", c1), ("H", at(c2, 1.09, -62)), ("H", at(c1, 1.085, -4)), ("H", at(c1, 1.085, 115))]
    return [(s, p[0], p[1], 0.0) for s, p in half] + [(s, -p[0], -p[1], 0.0) for s, p in half]


MOLECULES = {
    "water": [("O", 0, 0, 0.1173), ("H", 0, 0.7572, -0.4692), ("H", 0, -0.7572, -0.4692)],
    "formaldehyde": [("C", 0, 0, -0.5296), ("O", 0, 0, 0.6754), ("H", 0, 0.9359, -1.1123), ("H", 0, -0.9359, -1.1123)],
    "butadiene": _butadiene(),
}

# name: molecule, basis, method, states per spin, method line for ORCA
CASES = {
    "water_hf": ("water", "def2-SVP", "hf", 5, "HF"),
    "water_svwn": ("water", "def2-SVP", "svwn", 5, "LSD"),
    "water_pbe": ("water", "def2-SVP", "pbe", 5, "PBE"),
    "water_b3lyp": ("water", "def2-SVP", "b3lyp", 5, "B3LYP"),
    "formaldehyde_hf": ("formaldehyde", "def2-SVP", "hf", 5, "HF"),
    "formaldehyde_pbe": ("formaldehyde", "def2-SVP", "pbe", 5, "PBE"),
    "formaldehyde_b3lyp": ("formaldehyde", "def2-SVP", "b3lyp", 5, "B3LYP"),
    "butadiene_hf": ("butadiene", "def2-SVP", "hf", 4, "HF"),
    "butadiene_b3lyp": ("butadiene", "def2-SVP", "b3lyp", 4, "B3LYP"),
}
