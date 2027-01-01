#!/usr/bin/env python3
"""ECCE-SE tautomers (#1586): 2-hydroxypyridine and imidazole in the gas phase.

    tautomer_test.py ecce-se
CREST's --tautomerize finds the hydroxy form (H on O) and the 2-pyridone form
(H on N, C=O); a tautomer here is the same heavy-atom bonds with a hydrogen on
another atom.
"""
import math
import re
import subprocess
import sys
import tempfile
from pathlib import Path

failed = 0


def check(ok, what, detail=''):
    global failed
    failed += not ok
    print('ok  ' if ok else 'FAIL', what, '' if ok else detail)


# Ring N is atom 1, the oxygen atom 7, its hydrogen atom 8; angstrom.
ATOMS = [('N', 0, -1.39, 0), ('C', 1.2037, -.695, 0), ('C', 1.2037, .695, 0), ('C', 0, 1.39, 0),
         ('C', -1.2037, .695, 0), ('C', -1.2037, -.695, 0), ('O', 2.382, -1.375, 0), ('H', 2.85, -2.215, 0),
         ('H', 2.139, 1.235, 0), ('H', 0, 2.47, 0), ('H', -2.139, 1.235, 0), ('H', -2.139, -1.235, 0)]
RING_N, OXYGEN = 1, 7


def conformer_atoms(text, rank):
    block = re.search(r'^begin conformer %d .*\n([\s\S]*?)^end conformer' % rank, text, re.M)
    return [(r[1], [float(x) for x in r[2:5]]) for r in (l.split() for l in block.group(1).splitlines())]


def hydrogens_on(atoms, heavy):
    return sum(1 for s, p in atoms if s == 'H' and math.dist(p, atoms[heavy - 1][1]) < 1.25)


def accounted(text, name):
    # Every candidate is listed or counted under one of the reasons to drop it.
    count = lambda key: int((re.search(r'^%s (\d+)$' % key, text, re.M) or [0, -99])[1])
    dropped = sum(count(k) for k in ('conformer_duplicates', 'conformer_above_window', 'conformer_bonds_changed',
                                     'conformer_not_converged', 'tautomer_unmoved'))
    check(count('tautomer_candidates') == dropped + count('conformers_found'),
          name + ': every candidate is listed or counted as dropped',
          (count('tautomer_candidates'), dropped, count('conformers_found')))


with tempfile.TemporaryDirectory(prefix='eccese_taut_') as work:
    rows = '\n'.join('%s %s %s %s' % a for a in ATOMS)
    Path(work, 'gas.sein').write_text('runtype tautomerize\ntaut_window 120\ngeometry\n%s\nend\n' % rows)
    done = subprocess.run([sys.argv[1], 'gas.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = done.stdout.decode().replace('\r\n', '\n')
    check(done.returncode == 0, 'it runs', text[-300:])
    if done.returncode:
        sys.exit(1)
    table = re.findall(r'^(\d+) -\S+ (\S+) \S+ \d \S+$', text, re.M)
    relative = [float(x[1]) for x in table]
    check(len(relative) >= 2 and relative[0] == 0 and relative == sorted(relative),
          'tautomers listed lowest first', relative)
    found = re.search(r'^begin tautomers.*\n([\s\S]*?)^end tautomers', text, re.M)
    moves = [tuple(int(x) for x in l.split()[:3]) for l in found.group(1).splitlines()] if found else []
    check(len(moves) == len(relative), 'one row of the tautomer list for each structure', moves)
    check(any(m[1:] == (OXYGEN, RING_N) for m in moves), 'a hydrogen moved from the oxygen to the ring nitrogen', moves)
    check(any(m[1:] == (0, 0) for m in moves), 'the form that was given is listed', moves)
    hydroxy = pyridone = False
    for rank in range(1, len(relative) + 1):
        atoms = conformer_atoms(text, rank)
        check(len(atoms) == len(ATOMS), 'structure %d has the atoms of the input' % rank, len(atoms))
        hydroxy |= hydrogens_on(atoms, OXYGEN) == 1 and hydrogens_on(atoms, RING_N) == 0
        pyridone |= hydrogens_on(atoms, RING_N) == 1 and hydrogens_on(atoms, OXYGEN) == 0
    check(hydroxy, 'the hydroxy form: the hydrogen on the oxygen')
    check(pyridone, 'the 2-pyridone form: the hydrogen on the nitrogen')
    check(re.search(r'^charge 0$', text, re.M) and re.search(r'^runtype tautomerize$', text, re.M), 'neutral, runtype named')
    charges = re.search(r'^begin atoms.*\n([\s\S]*?)^end atoms', text, re.M).group(1).splitlines()
    check(abs(sum(float(l.split()[-1]) for l in charges)) < 1e-3, 'the lowest structure is neutral')
    accounted(text, '2-hydroxypyridine')

# Imidazole: the hydrogen atom from N1 on N3 is the given form again, by symmetry.
IMIDAZOLE = [('C', .94046, -.76002, .00196), ('C', -.39443, -1.08824, .00232), ('N', -1.17169, .04100, .00478),
             ('C', -.32497, 1.04466, .00526), ('N', .96904, .60713, .00197), ('H', 1.83949, -1.35909, .00114),
             ('H', -.83770, -2.07575, .00128), ('H', -.58524, 2.09461, .00790), ('H', 1.79240, 1.19328, .00029)]
with tempfile.TemporaryDirectory(prefix='eccese_taut_') as work:
    rows = '\n'.join('%s %s %s %s' % a for a in IMIDAZOLE)
    Path(work, 'imid.sein').write_text('runtype tautomerize\ntaut_window 400\ngeometry\n%s\nend\n' % rows)
    done = subprocess.run([sys.argv[1], 'imid.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = done.stdout.decode().replace('\r\n', '\n')
    check(done.returncode == 0, 'imidazole: it runs', text[-300:])
    if not done.returncode:
        accounted(text, 'imidazole')
        relative = [float(x[1]) for x in re.findall(r'^(\d+) -\S+ (\S+) \S+ \d \S+$', text, re.M)]
        found = re.search(r'^begin tautomers.*\n([\s\S]*?)^end tautomers', text, re.M)
        moves = [tuple(int(x) for x in l.split()[:3]) for l in found.group(1).splitlines()] if found else []
        check(all(abs(a - b) > 0.01 for a, b in zip(relative, relative[1:])),
              'imidazole: forms that the symmetry makes equal count once', list(zip(moves, relative)))
        check(moves[:1] == [(1, 0, 0)], 'imidazole: the given form is the lowest, listed as such', moves)
sys.exit(1 if failed else 0)
