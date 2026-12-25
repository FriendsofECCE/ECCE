"""The functions of scripts/ecce_minerals.py done by atomipy itself (needs numpy):
the oracle for minerals_test.py.  Put it in place of minff_topology.mff."""
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                                "third_party", "python"))
import atomipy as ap      # noqa: E402
import numpy as np        # noqa: E402


def import_structure(path):
    return ap.import_auto(path)


def replicate(atoms, box, times):
    return ap.replicate_system(atoms, box, list(times))[:2]


def random_order(seed=None):
    if seed is not None:
        np.random.seed(seed)


def substitute(atoms, box, count, old, new, min_distance, order):
    return ap.substitute(atoms, box, count, old, new, min_distance)[0]


minff, clayff, write_gro = ap.minff, ap.clayff, ap.write_gro


def write_itp(atoms, box, path, molecule="MIN", angle_k=500):
    ap.write_itp(atoms, box, path, molecule_name=molecule, KANGLE=angle_k)
