#!/usr/bin/env python3
"""ECCE-SE protonation sites (#1585): 4-aminopyridine in the gas phase and in water,
acetamide in the gas phase.

    protonation_test.py ecce-se
CREST puts the proton on the ring nitrogen first; the amine nitrogen is the
less basic site and lies higher. The two ring carbons on each side of the ring
are equal sites and count once. Every candidate is either listed or counted
as dropped.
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


# Ring N is atom 1, the amine N atom 7; angstrom.
R = 1.39
ATOMS = [('N', 0, -R, 0), ('C', 1.2037, -.695, 0), ('C', 1.2037, .695, 0), ('C', 0, R, 0),
         ('C', -1.2037, .695, 0), ('C', -1.2037, -.695, 0), ('N', 0, 2.75, 0),
         ('H', 2.139, -1.235, 0), ('H', 2.139, 1.235, 0), ('H', -2.139, 1.235, 0), ('H', -2.139, -1.235, 0),
         ('H', .86, 3.28, 0), ('H', -.86, 3.28, 0)]
RING_N, AMINE_N = 1, 7
EQUAL = ({2, 6}, {3, 5})  # ring carbons that the symmetry makes equal
# CC(N)=O: N is atom 3, O atom 4.
ACETAMIDE = [('C', 1.13206, -.00345, .07357), ('C', 2.63377, -.04009, .06207), ('N', 3.25338, 1.11621, .42498),
             ('O', 3.27737, -1.03460, -.25006), ('H', .75479, .97583, .38092), ('H', .76179, -.75600, .77483),
             ('H', .76179, -.22032, -.93195), ('H', 2.75942, 1.95632, .68865), ('H', 4.26512, 1.12369, .42733)]


def conformer_atoms(text, rank):
    block = re.search(r'^begin conformer %d .*\n([\s\S]*?)^end conformer' % rank, text, re.M)
    return [(r[1], [float(x) for x in r[2:5]]) for r in (l.split() for l in block.group(1).splitlines())]


def run(work, name, atoms, solvent=''):
    rows = '\n'.join('%s %s %s %s' % a for a in atoms)
    Path(work, name + '.sein').write_text('runtype protonate\nprot_window 400\n%sgeometry\n%s\nend\n' % (solvent, rows))
    done = subprocess.run([sys.argv[1], name + '.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = done.stdout.decode().replace('\r\n', '\n')
    check(done.returncode == 0, name + ': it runs', text[-300:])
    if done.returncode:
        return None, [], []
    table = re.findall(r'^(\d+) -\S+ (\S+) \S+ \d \S+$', text, re.M)
    relative = [float(x[1]) for x in table]
    block = re.search(r'^begin protonation_sites.*\n([\s\S]*?)^end protonation_sites', text, re.M)
    rows = [l.split() for l in block.group(1).splitlines()] if block else []
    # Every candidate is listed or counted under one of the reasons to drop it.
    count = lambda key: int((re.search(r'^%s (\d+)$' % key, text, re.M) or [0, -99])[1])
    dropped = sum(count(k) for k in ('conformer_duplicates', 'conformer_above_window', 'conformer_bonds_changed',
                                     'conformer_not_converged'))
    check(count('protonation_candidates') == dropped + count('conformers_found') and count('conformers_found') == len(rows),
          name + ': every candidate is listed or counted as dropped',
          (count('protonation_candidates'), dropped, count('conformers_found')))
    return text, relative, rows


with tempfile.TemporaryDirectory(prefix='eccese_prot_') as work:
    for name, solvent in (('gas', ''), ('water', 'solvent water\n')):
        text, relative, rows = run(work, name, ATOMS, solvent)
        if text is None:
            continue
        check(len(relative) >= 2 and relative[0] == 0 and relative == sorted(relative),
              name + ': sites listed lowest first', relative)
        listed = [int(r[1]) for r in rows]
        check(listed[:1] == [RING_N] and AMINE_N in listed[1:], name + ': ring N lowest, amine N higher', listed)
        check(not any(pair <= set(listed) for pair in EQUAL) and
              all(abs(a - b) > 0.01 for a, b in zip(relative, relative[1:])),
              name + ': equal ring carbons count once', list(zip(listed, relative)))
        equal = {int(r[1]): set(int(a) for a in r[3].split(',')) for r in rows if len(r) > 3}
        check(all(equal.get(a) == pair for pair in EQUAL for a in pair if a in equal),
              name + ': the row of a ring carbon names both equal atoms', equal)
        # The same from the geometry: the new hydrogen atom (the last) sits on one atom.
        for rank, want in ((1, RING_N),):
            atoms = conformer_atoms(text, rank)
            check(len(atoms) == len(ATOMS) + 1 and atoms[-1][0] == 'H', name + ': one atom more, a hydrogen', len(atoms))
            near = min(range(len(atoms) - 1), key=lambda i: math.dist(atoms[i][1], atoms[-1][1]))
            check(near + 1 == want and math.dist(atoms[near][1], atoms[-1][1]) < 1.2,
                  name + ': the proton is on the ring nitrogen', near + 1)
        charges = re.search(r'^begin atoms.*\n([\s\S]*?)^end atoms', text, re.M).group(1).splitlines()
        check(len(charges) == len(ATOMS) + 1 and abs(sum(float(l.split()[-1]) for l in charges) - 1) < 1e-3,
              name + ': the result is a cation of the lowest', len(charges))
        check(re.search(r'^charge 0$', text, re.M) and re.search(r'^runtype protonate$', text, re.M),
              name + ': charge is that before protonation')
    # The O and the N of an amide are different sites, never merged.
    text, relative, rows = run(work, 'acetamide', ACETAMIDE)
    if text is not None:
        listed = [int(r[1]) for r in rows]
        check(listed[:1] == [4] and 3 in listed[1:], 'acetamide: O lowest, N higher', listed)
sys.exit(1 if failed else 0)
