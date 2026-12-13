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
#  The input stream is essentially taken directly from the g03 fort.7
#  file so look at one of those to understand the incoming format.
#  For U* theories both alpha and beta MOs will appear and must be
#  parsed into separate properties.  The alphas come first followed by
#  the betas.
#
###############################################################################
import re
import sys
from xtb_parse import configure_streams, number

configure_streams()

# These keys change when beta data appears in the stream.
which = 'alpha'
ekey, mokey = b'ORBENG', b'MO'
norb = nbas = occupied = loop = 0
energies = values = b''

# Print the global tables using the current spin property keys.
def print_tables():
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
    if (re.search(rb'^\(', line, re.ASCII)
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
        norb += 1
        # fort.7 uses Fortran D exponents; energies keep the original digits.
        # Replace the D exponent with e without reformatting the field.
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
            # Leading whitespace must not count as a basis-function field.
            line = line.lstrip(b' \t\n\r\f\v')
            nbas += len(line.split())
        values += line + b'\n'
print_tables()
