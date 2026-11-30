#!/usr/bin/env python3
###############################################################################
#
# $Source$
#
#
# Purpose:
#
# Command line parameters:
#           
# Description:
#   Script used to output most of the NWChem Car-Parrinello scalar values
#
#   The key argument is a PID, so identify scalar variable names from
#   the first line of text.
#
##############################################################################

import sys
from nwchem_parse import configure_streams, match, out

configure_streams()
source = sys.stdin.buffer

line = source.readline()
key, unit = b"", b""
for label, candidate in ((b"total energy", b"TECPVEC"),
                         (b"total kinetic", b"KECPVEC"),
                         (b"potential energy", b"PECPVEC"),
                         (b"electron kinetic", b"EKCPVEC"),
                         (b"ion kinetic", b"IKCPVEC"),
                         (b"time", b"TIMECPVEC"),
                         (b"orbital gradient norm", b"OGRADNORMCPVEC"),
                         (b"gradient norm", b"GRADNORMCPVEC")):
    if match(label, line):
        key, unit = candidate, b"units:\na.u.\n"
        break
value = source.readline()
out(b"key: %s\nsize:\n1\nvalues:\n%s\n%sEND\n" % (key, value, unit))
