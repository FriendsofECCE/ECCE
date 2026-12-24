#!/usr/bin/env python3
"""The elements ECCE-PW has pseudopotentials for; ai.eccepw and eccepw_check.py read them."""
# third_party/pseudodojo/pbe: valence electrons, and the cutoffs (Hartree) that
# PseudoDojo 0.4 recommends as low, normal and high.
PBE = {
    'H': (1, 32, 36, 42), 'Li': (3, 33, 37, 41), 'C': (4, 37, 41, 45), 'N': (5, 36, 42, 48),
    'O': (6, 36, 42, 48), 'F': (7, 36, 42, 48), 'Na': (9, 38, 44, 48), 'Mg': (10, 38, 42, 48),
    'Al': (3, 16, 20, 26), 'Si': (4, 14, 18, 24), 'P': (5, 18, 22, 28), 'S': (6, 20, 26, 32),
    'Cl': (7, 25, 29, 33), 'Ar': (8, 29, 33, 37), 'K': (9, 33, 37, 43), 'Ca': (10, 28, 34, 38),
    'Ti': (12, 38, 42, 46), 'Fe': (16, 41, 45, 53), 'Ni': (18, 45, 49, 55), 'Cu': (19, 42, 46, 52),
    'Zn': (20, 38, 42, 48), 'Ga': (13, 36, 40, 46), 'Ge': (14, 35, 39, 45), 'As': (15, 38, 42, 48),
    'Ag': (19, 37, 41, 47), 'Cs': (9, 19, 25, 29), 'Au': (19, 32, 38, 44), 'Po': (16, 28, 32, 38),
}
TABLES = {'PBE': PBE, 'LDA': {'Si': (4, 12, 16, 22)}}
# A crystal of these alone conducts, but for CsAu, which is a semiconductor.
METALS = set('Li Na Mg Al K Ca Ti Fe Ni Cu Zn Ga Ag Cs Au Po'.split())
