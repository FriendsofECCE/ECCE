#!/usr/bin/env python3
################################################################################
#
# Purpose:
# Parses MOPAC's "EIGENVECTORS" block into MO/ORBENG/ORBSYM (and
# MOBETA/ORBENGBETA/ORBSYMBETA for UHF).  Requires ai.mopac to put
# "VECTORS ALLVEC" on the keyword line -- without VECTORS the block is
# not printed at all, and without ALLVEC only the occupied set is.
#
# Real MOPAC 23.1.2 shape, column-groups of as many orbitals as fit the
# page width (6 for water, 8 for ethanol -- it is width-driven, never
# assume a fixed count):
#
#                 EIGENVECTORS
#
#    Root No.       1         2         3         4         5         6
#
#                  1 a1      1 b2      2 a1      1 b1      3 a1      2 b2
#
#                -29.619   -17.837   -14.219   -12.116     4.050     6.350
#
#   S   O    1    0.8516    0.0000    0.4261   -0.0000   -0.3055   -0.0000
#   Px  O    1   -0.0000    0.0000    0.0000    1.0000    0.0000    0.0000
#   ...
#
# Groups are separated by BLANK LINES, and the block as a whole ends with
# blank lines too -- the two are indistinguishable, which is why the
# .desc entry has to end on "NET ATOMIC CHARGES" and [MULLIKEN] is
# anchored past that line rather than on it.  Do not "fix" that by
# ending this block on a blank line.
#
# UHF prints "ALPHA EIGENVECTORS" and then "BETA EIGENVECTORS".  They do
# NOT arrive as two separate invocations: the .desc End is "NET ATOMIC
# CHARGES", which lies past both, so eccejobmonitor hands this script one
# block containing both spins.  Hence the per-spin accumulation below --
# an earlier version simply switched its output keys on seeing the BETA
# header and silently dropped the whole alpha set.  Skip=0 feeds the
# Begin-matching line so the spin headers are visible here at all.
#
# The symmetry label is TWO tokens ("1 a1"): an index within the irrep
# and the irrep itself.  Only the irrep is kept -- MoPanel::fillGraph()
# groups the orbital plot by this string, so keeping the index would put
# every orbital in a group of its own.
#
# MOPAC prints eigenvalues in eV; ECCE's ORBENG is Hartree (MoPanel
# hard-codes the column label "Energy Hartree"), so they are converted.
#
################################################################################


import re
import sys
from xtb_parse import configure_streams, fields, number

configure_streams()
# Keep original bytes for verbatim labels; UTF-8 replacement is for parsing.
EV_PER_HARTREE = 27.211386245988
#  Per spin: 0 = alpha (or the only set, for RHF), 1 = beta.
spin = [dict(eng={}, sym={}, coeff={}, nbas=0) for _ in range(2)]
cur = row = 0
saw_beta = saw_header = False
# orbital indices of the group being read
# basis function row within the current group
group = []
for raw in sys.stdin.buffer:
    line = raw.decode('utf-8', 'replace')
    line = line.rstrip("\n")
    if re.search(r"BETA\s+EIGENVECTORS", line, re.ASCII | re.I):
        spin[cur]['nbas'] = max(row, spin[cur]['nbas'])
        cur, row, saw_header, saw_beta = 1, 0, False, True
        continue
    if re.search(r"EIGENVECTORS", line, re.ASCII | re.I):
        continue
    #  "Root No.  1  2  3 ..." opens a new column-group.
    m = re.search(r"^\s*Root No\.\s+(\d[\d\s]*)$", line, re.ASCII)
    if m:
        spin[cur]['nbas'] = max(row, spin[cur]['nbas'])
        group = [number(x, integer=True) - 1 for x in fields(m[1])]
        row, saw_header = 0, True
        continue
    if not saw_header or re.search(r"^\s*$", line, re.ASCII):
        continue
    #  Symmetry labels: pairs of "<n> <irrep>".  Recognised before the
    #  eigenvalue line because both are numeric-looking; this one always
    #  has an alphabetic token, which an eigenvalue row never does.
    if (re.search(r"^\s*\d+\s+[A-Za-z]", line, re.ASCII) and
            not re.search(r"^\s*[A-Za-z]", line, re.ASCII)):
        tok = fields(raw.decode('latin1'))
        for i in range(min(len(tok) // 2, len(group))):
            spin[cur]['sym'][group[i]] = tok[2*i+1]
        continue
    #  Eigenvalues: a row of plain signed decimals and nothing else.
    if re.search(r"^\s*-?\d+\.\d+(\s+-?\d+\.\d+)*\s*$", line, re.ASCII):
        for i, value in enumerate(fields(line)[:len(group)]):
            spin[cur]['eng'][group[i]] = number(value) / EV_PER_HARTREE
        continue
    #  Coefficient row: "<AO label> <element> <atom no> <values...>"
    m = re.search(r"^\s*[A-Za-z]+\s+\S+\s+\d+\s+(.+)$", line, re.ASCII)
    if m:
        for i, value in enumerate(fields(m[1])[:len(group)]):
            spin[cur]['coeff'][group[i], row] = fields(raw.decode('latin1'))[3+i]
        row += 1
spin[cur]['nbas'] = max(row, spin[cur]['nbas'])


#  A hole means a column-group was misread, so the vector no longer lines
#  up index for index with the others.  MoPanel reverses the energy,
#  occupancy and symmetry vectors INDEPENDENTLY and then indexes them all
#  by the same row, so a short or gappy vector shifts rather than running
#  out -- it mislabels every row.  Emit nothing instead.
def complete(values, n):
    return len(values) == n and all(values.get(i) not in (None, '') for i in range(n))


def emit(idx, mo_key, eng_key, sym_key):
    data = spin[idx]
    nmo = max(data['eng'], default=-1) + 1
    nbas = data['nbas']
    if not nmo or not nbas or not complete(data['eng'], nmo):
        return
    print('key: {}\nsize:\n{}\nvalues:'.format(eng_key, nmo))
    print(''.join('%.6f ' % data['eng'][i] for i in range(nmo)))
    print('units:\nHartree\nEND')
    if complete(data['sym'], nmo):
        print('key: {}\nsize:\n{}\nrowlabels:'.format(sym_key, nmo))
        print(''.join(' {} '.format(i) for i in range(1, nmo+1)))
        print('values:')
        sys.stdout.flush()
        sys.stdout.buffer.write((' '.join(data['sym'][i] for i in range(nmo))+'\n').encode('latin1'))
        print('END')
    print('key: {}\nsize:\n{} {}\nrowlabels:'.format(mo_key, nmo, nbas))
    for i in range(1, nmo+1):
        print('MO-{} '.format(i), end='\n' if i % 8 == 0 else '')
    print('\ncolumnlabels:')
    for i in range(1, nbas+1):
        print('BasFun-{} '.format(i), end='\n' if i % 6 == 0 else '')
    print('\nvalues:')
    for m in range(nmo):
        sys.stdout.flush()
        sys.stdout.buffer.write((''.join(data['coeff'].get((m,b), '0.0000')+' ' for b in range(nbas))+'\n').encode('latin1'))
    print('END')


emit(0, 'MO', 'ORBENG', 'ORBSYM')
if saw_beta:
    emit(1, 'MOBETA', 'ORBENGBETA', 'ORBSYMBETA')
