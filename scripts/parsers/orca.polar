#!/usr/bin/env python3
################################################################################
#
# Purpose:
# Static polarizability ("%elprop Polar 1") into POLARIZ as XX XY XZ YY YZ ZZ,
# the shape ecceqm.parse and gaussian-16.db give it. ORCA prints the raw
# Cartesian tensor in atomic units (bohr^3), and the property carries no
# units line, as for the other two codes.
#
#   The raw cartesian tensor (atomic units):
#         12.627734925         0.000000000        -0.000000000
#          0.000000000        12.627734925         0.000000000
#         -0.000000000         0.000000000        12.627734925
#
################################################################################

import re
import sys

from xtb_parse import configure_streams

configure_streams()

rows = []
for line in sys.stdin:
    f = line.split()
    if len(f) == 3 and all(re.fullmatch(r"[-+]?\d+\.\d+", x, re.ASCII) for x in f):
        rows.append(f)
    if len(rows) == 3:
        break
if len(rows) == 3:
    values = rows[0] + rows[1][1:] + rows[2][2:]
    print("key: POLARIZ\nsize:\n6\nrowlabels:\nXX XY XZ YY YZ ZZ\nvalues:\n{}\nEND".format(" ".join(values)))
