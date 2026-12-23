#!/usr/bin/env python3
# Mayer bond orders for the Bond Orders panel: one row per atom pair, labelled
# C1-O2 (atoms counted from 1), with the distance and the order.
import math
import re
import sys

LIMIT = 0.1  # the smallest order ORCA and ECCE-QM list


def lines():
    # A stray byte must not crash the parse.
    return (raw.decode("ascii", "replace").rstrip("\r\n") for raw in sys.stdin.buffer)


def emit(rows):
    """rows: (i, j, symbol i, symbol j, distance or None, order), atoms from 0."""
    rows = sorted((i, j, a, b, d, o) if i < j else (j, i, b, a, d, o)
                  for i, j, a, b, d, o in rows)
    if not rows or any(row[4] is None for row in rows):
        return
    print("key: BONDORDER\nsize:\n%d 2\nrowlabels:" % len(rows))
    print("\n".join("%s%d-%s%d" % (a, i + 1, b, j + 1) for i, j, a, b, _, _ in rows))
    print("columnlabels:\nDistance/Angstrom Order\nvalues:")
    print("\n".join("%.4f %.4f" % row[4:] for row in rows))
    print("units:\nNA\nEND", flush=True)


def distance(atoms, i, j):
    if max(i, j) >= len(atoms):
        return None
    return math.dist(atoms[i], atoms[j])


NUMBER = r"\s+(-?\d+\.\d+)"
