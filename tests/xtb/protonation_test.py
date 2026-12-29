#!/usr/bin/env python3
"""ECCE-SE protonation sites (#1585): 4-aminopyridine in the gas phase and in water.

    protonation_test.py ecce-se
CREST puts the proton on the ring nitrogen first; the amine nitrogen is the
less basic site and lies higher.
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


def conformer_atoms(text, rank):
    block = re.search(r'^begin conformer %d .*\n([\s\S]*?)^end conformer' % rank, text, re.M)
    return [(r[1], [float(x) for x in r[2:5]]) for r in (l.split() for l in block.group(1).splitlines())]


with tempfile.TemporaryDirectory(prefix='eccese_prot_') as work:
    for name, solvent in (('gas', ''), ('water', 'solvent water\n')):
        rows = '\n'.join('%s %s %s %s' % a for a in ATOMS)
        Path(work, name + '.sein').write_text('runtype protonate\nprot_window 400\n%sgeometry\n%s\nend\n' % (solvent, rows))
        done = subprocess.run([sys.argv[1], name + '.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        text = done.stdout.decode().replace('\r\n', '\n')
        check(done.returncode == 0, name + ': it runs', text[-300:])
        if done.returncode:
            continue
        table = re.findall(r'^(\d+) -\S+ (\S+) \S+ \d \S+$', text, re.M)
        relative = [float(x[1]) for x in table]
        check(len(relative) >= 2 and relative[0] == 0 and relative == sorted(relative),
              name + ': sites listed lowest first', relative)
        sites = re.search(r'^begin protonation_sites.*\n([\s\S]*?)^end protonation_sites', text, re.M)
        listed = [int(l.split()[1]) for l in sites.group(1).splitlines()] if sites else []
        check(listed[:1] == [RING_N] and AMINE_N in listed[1:], name + ': ring N lowest, amine N higher', listed)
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
sys.exit(1 if failed else 0)
