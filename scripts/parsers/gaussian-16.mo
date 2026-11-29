#!/usr/bin/env python3
###############################################################################
#
#
#
# Purpose:
#
# Description:
#
#
#  The input stream is essentially taken directly from the g09 fort.7
#  file so look at one of those to understand the incoming format.
#  For U* theories both alpha and beta MOs will appear and must be
#  parsed into separate properties.  The alphas come first followed by
#  the betas.
#
###############################################################################
# Where an orbital began is retained so a half-written one is dropped whole.
#  The Fortran format line -- "(5D15.8)" -- is what separates Gaussian's
#  archive entry at the top of fort.7 from the MO data.  Matching a bare
#  leading "(" is not enough: the archive is wrapped at 80 columns, and a
#  route section like "Opt=()" can put "()" at the start of a
#  continuation line, which ended the skip early and fed the rest of the
#  archive in as MO coefficients (issue #108).
#
# norb is 0 whenever fort.7 held no MO coefficient block at all --
# e.g. a job run without pop=full, whose punch file is nothing but the
# archive entry ("1\1\GINC-...\\@").  The Fortran-format marker line
# this script's first loop waits for ("(5D15.8)") never appears, so the
# whole file is consumed as the pre-MO skip and nothing is left to
# parse.  Printing size:0 here writes a property whose 'rows' attribute
# is 0, which PropertyInterpreter rejects as invalid XML and the whole
# record is dropped (issue #160).  Emit nothing instead: no MO data
# was actually captured, so this is a silently-absent property, the
# same shape as every other runtype-gated no-op script here, not a
# corrupt one.
# A fort.7 that is still being written ends part-way through an orbital:
# a short row of coefficients, or a last number cut off in its exponent.
# Drop that orbital whole -- a ragged matrix is worse than a shorter one.
# (Orbital 1 sets the row length, so it cannot be judged.)
## ORBITAL ENERGIES
## ORBITAL OCCUPATIONS
import re
import sys
from xtb_parse import configure_streams, number

configure_streams()

import pertab

which = 'alpha'
ekey, mokey = b'ORBENG', b'MO'
norb = nbas = occupied = loop = tokens = 0
bad = False
energies = values = b''
mark = None

def print_tables():
    global norb, occupied, energies, values, loop, mark
    if not norb:
        return
    if norb > 1 and mark and (tokens != nbas or bad):
        energies, values, loop = energies[:mark[0]], values[:mark[1]], mark[2]
        norb -= 1
        mark = None
        occupied = min(occupied, norb)
    labels = b''
    for n in range(occupied, 0, -1):
        labels += b'LUMO-%d ' % n + (b'\n' if n % 10 == 0 else b'')
    labels += b'\n'
    for n in range(1, norb - occupied + 1):
        labels += b'HOMO-%d ' % n + (b'\n' if n % 10 == 0 else b'')
    labels += b'\n'
    out = b'key: ' + ekey + b'\nsize:\n%d\nrowlabels:\n' % norb + labels
    out += b'values:\n' + energies + b'\nunits:\nHartree\nEND\n'
    out += b'key: ' + mokey + b'\nsize:\n%d %d\nrowlabels:\n' % (norb, nbas)
    for n in range(1, nbas + 1):
        out += b'BasFun-%d ' % n + (b'\n' if n % 8 == 0 else b'')
    out += b'\ncolumnlabels:\n' + labels + b'values:\n' + values + b'\nEND\n'
    sys.stdout.buffer.write(out)

lines = iter(sys.stdin.buffer)
for line in lines:
    if (re.search(rb'^\(\s*\d*\s*[A-Za-z]\d+\.\d+\s*\)\s*$', line, re.ASCII)
            or re.search(rb'^\s*\d\s*$', line, re.ASCII)):
        break
for line in lines:
    line = line[:-1]  # chop removes one byte even on a final line without LF.
    if re.search(rb'^\(|^\s*\d\s*$', line, re.ASCII):
        continue
    m = re.search(rb'^\s*(\d+) (\S+)\s*(\S+)\s*OE=\s*(\S+)', line, re.ASCII)
    if m:
        energy = m[4]
        if re.search(rb'Beta', m[2], re.ASCII) and which == 'alpha':
            which = 'beta'
            print_tables()
            ekey, mokey = b'ORBENGBETA', b'MOBETA'
            norb = nbas = occupied = loop = 0
            energies = values = b''
        mark = (len(energies), len(values), loop)
        tokens, bad = 0, False
        norb += 1
        # fort.7 uses Fortran D exponents; energies keep the original digits.
        energy = energy.replace(b'D', b'e', 1)
        energies += b' ' + energy + (b'\n' if loop % 4 == 0 else b'')
        if number(energy.decode('utf-8', 'replace')) >= 0 and not occupied:
            occupied = norb - 1
        loop += 1
    elif line == b'\x01':
        break
    else:
        line = re.sub(rb'D(...)', rb'e\1 ', line, flags=re.ASCII)
        if norb == 1:
            line = line.lstrip(b' \t\n\r\f\v')
            nbas += len(line.split())
        for tok in line.split():
            tokens += 1
            if not re.search(rb'^[-+]?\d*\.?\d+([eE][-+]?\d+)?$', tok, re.ASCII):
                bad = True
        values += line + b'\n'
print_tables()
