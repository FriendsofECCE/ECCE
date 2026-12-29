#!/usr/bin/env python3
"""ECCE-SE solvation shell (#1588): ammonia and three waters in the gas phase.

    solvation_shell_test.py ecce-se
Every added water must bind (negative energy), the cluster must hold four
molecules by bond graph, and each water must sit at hydrogen-bond distance
of another molecule.
"""
import math
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

failed = 0


def check(ok, what, detail=''):
    global failed
    failed += not ok
    print('ok  ' if ok else 'FAIL', what, '' if ok else detail)


AMMONIA = [('N', 0, 0, .12), ('H', 0, .94, -.28), ('H', .81, -.47, -.28), ('H', -.81, -.47, -.28)]


def molecules(atoms):
    """Connected pieces by covalent distance (1.25 x the sum of radii of H, N, O)."""
    radius = {'H': .31, 'N': .71, 'O': .66}
    seen, pieces = set(), []
    for start in range(len(atoms)):
        if start in seen:
            continue
        piece, todo = [], [start]
        seen.add(start)
        while todo:
            i = todo.pop()
            piece.append(i)
            for j in range(len(atoms)):
                if j not in seen and math.dist(atoms[i][1], atoms[j][1]) < 1.25 * (radius[atoms[i][0]] + radius[atoms[j][0]]):
                    seen.add(j)
                    todo.append(j)
        pieces.append(sorted(piece))
    return pieces


with tempfile.TemporaryDirectory(prefix='eccese_shell_') as work:
    rows = '\n'.join('%s %s %s %s' % a for a in AMMONIA)
    Path(work, 'a.sein').write_text('runtype solvate\nshell_solvent water\nnsolv 3\ngeometry\n%s\nend\n' % rows)
    began = time.time()
    done = subprocess.run([sys.argv[1], 'a.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = done.stdout.decode().replace('\r\n', '\n')
    check(done.returncode == 0, 'it runs', text[-300:])
    check(time.time() - began < 60, 'it is quick', time.time() - began)
    steps = re.findall(r'^shell_step (\d+) (\S+) (\S+)$', text, re.M)
    check([int(s[0]) for s in steps] == [1, 2, 3], 'three steps', steps)
    check(all(float(s[2]) < 0 for s in steps), 'every step binds', steps)
    table = re.search(r'^begin solvation_shell.*\n([\s\S]*?)^end solvation_shell', text, re.M)
    check(table is not None and len(table.group(1).splitlines()) == 3, 'the solvation_shell table has three rows')
    check(re.search(r'^shell_mean_binding \S+$', text, re.M) is not None, 'the mean binding is given')
    block = re.search(r'^begin atoms.*\n([\s\S]*?)^end atoms', text, re.M)
    atoms = [(r[1], [float(x) for x in r[3:6]]) for r in (l.split() for l in block.group(1).splitlines())] if block else []
    check(len(atoms) == 13, 'ammonia and three waters are 13 atoms', len(atoms))
    if len(atoms) == 13:
        pieces = molecules(atoms)
        check(sorted(len(p) for p in pieces) == [3, 3, 3, 4], 'four molecules in the cluster', [len(p) for p in pieces])
        for piece in pieces:
            if len(piece) != 3:
                continue
            oxygen = next(i for i in piece if atoms[i][0] == 'O')
            others = [j for j in range(len(atoms)) if j not in piece]
            near = min(math.dist(atoms[oxygen][1], atoms[j][1]) for j in others if atoms[j][0] in 'NO')
            hbond = min(math.dist(atoms[oxygen][1], atoms[j][1]) for j in others if atoms[j][0] == 'H')
            hbond = min(hbond, min(math.dist(atoms[i][1], atoms[j][1]) for i in piece if atoms[i][0] == 'H'
                                   for j in others if atoms[j][0] in 'NO'))
            check(near < 3.2 or hbond < 2.5, 'a water binds to the cluster', (near, hbond))
sys.exit(1 if failed else 0)
