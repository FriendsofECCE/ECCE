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
    "nh2": [("N", 0, 0, 0.1415), ("H", 0, 0.8038, -0.4953), ("H", 0, -0.8038, -0.4953)],
    "ch3": [("C", 0, 0, 0), ("H", 1.079, 0, 0), ("H", -0.5395, 0.9344414, 0), ("H", -0.5395, -0.9344414, 0)],
}

# name: molecule, basis, method, states per spin, method line for ORCA, and
# "full" for the full equations.  A method with u in front: a doublet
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
    "water_hf_full": ("water", "def2-SVP", "hf", 5, "HF", "full"),
    "water_pbe_full": ("water", "def2-SVP", "pbe", 5, "PBE", "full"),
    "water_b3lyp_full": ("water", "def2-SVP", "b3lyp", 5, "B3LYP", "full"),
    "formaldehyde_hf_full": ("formaldehyde", "def2-SVP", "hf", 5, "HF", "full"),
    "formaldehyde_b3lyp_full": ("formaldehyde", "def2-SVP", "b3lyp", 5, "B3LYP", "full"),
    "butadiene_b3lyp_full": ("butadiene", "def2-SVP", "b3lyp", 4, "B3LYP", "full"),
    "nh2_uhf": ("nh2", "def2-SVP", "uhf", 5, "UHF"),
    "nh2_upbe": ("nh2", "def2-SVP", "upbe", 5, "UKS PBE"),
    "nh2_ub3lyp": ("nh2", "def2-SVP", "ub3lyp", 5, "UKS B3LYP"),
    "ch3_ub3lyp": ("ch3", "def2-SVP", "ub3lyp", 6, "UKS B3LYP"),
    "nh2_uhf_full": ("nh2", "def2-SVP", "uhf", 8, "UHF", "full"),
    "nh2_ub3lyp_full": ("nh2", "def2-SVP", "ub3lyp", 5, "UKS B3LYP", "full"),
    "water_camb3lyp": ("water", "def2-SVP", "cam-b3lyp", 5, "CAM-B3LYP"),
    "formaldehyde_camb3lyp": ("formaldehyde", "def2-SVP", "cam-b3lyp", 5, "CAM-B3LYP"),
    "formaldehyde_wb97x": ("formaldehyde", "def2-SVP", "wb97x", 5, "wB97X"),
    "formaldehyde_camb3lyp_full": ("formaldehyde", "def2-SVP", "cam-b3lyp", 5, "CAM-B3LYP", "full"),
    "butadiene_camb3lyp": ("butadiene", "def2-SVP", "cam-b3lyp", 4, "CAM-B3LYP"),
    "nh2_ucamb3lyp": ("nh2", "def2-SVP", "ucam-b3lyp", 5, "UKS CAM-B3LYP"),
}


def options(name):
    """(full equations?, unrestricted doublet?) of a case."""
    return "full" in CASES[name][5:], CASES[name][2].startswith("u")
