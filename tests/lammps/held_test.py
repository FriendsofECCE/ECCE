#!/usr/bin/env python3
"""Atoms held fixed in the Builder, in a LAMMPS run (#1483): the deck, and a
copper slab at 300 K whose bottom layers are held.

    tests/lammps/held_test.py        (without lmp the decks only)
"""
import re
import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from metals_test import crystal                                   # noqa: E402
from systems import Checker, deck, run                      # noqa: E402

MD = 'Molecular Dynamics'
COPPER = dict(theory='EAM', Potential='Cu_mishin1.eam.alloy')
check = Checker()


def con(*groups):
    return '<GeomConstraintModel>\n' + ''.join(
        '<Constraint type="%s" strict="true">\n<Value>0</Value>\n<Group>%s</Group>\n</Constraint>\n' % (
            kind, ' '.join(map(str, atoms))) for kind, atoms in groups) + '</GeomConstraintModel>\n'


def slab():
    atoms, cell = crystal(['Cu'], 'fcc', 3.615, 5)
    cell = [list(row) for row in cell]
    cell[2][2] += 15.0
    return atoms, cell, [i for i, a in enumerate(atoms) if a[1][2] < 3.0]


def decks(top, atoms, cell, held):
    n = [0]

    def make(text, runtype=MD, **settings):
        n[0] += 1
        return deck(top / str(n[0]), atoms, cell, runtype, con=text, **dict(COPPER, **settings))
    plain = make(None)[0]
    check(plain and make(con(('Bond', [0, 1])))[0] == plain, 'another kind of constraint leaves the input as it was')
    text = make(con(('Fixed', held), ('Fixed', [7]), ('Bond', [20, 21])))[0] or ''
    ids = set()
    for line in re.findall(r'^group ecce_held id (.*)$', text, re.M):
        for item in line.split():
            a, _, b = item.partition(':')
            ids.update(range(int(a), int(b or a) + 1))
    check(ids == {i + 1 for i in held} | {8}, 'the held atoms, from 1', sorted(ids)[:9])
    check(' ecce_moving nvt temp ' in text and 'velocity ecce_moving create' in text and
          'fix integrate all' not in text and 'velocity all' not in text, 'only the others are moved and heated')
    text = make(con(('Fixed', held)), 'Geometry')[0] or ''
    check('setforce 0 0 0' in text and 'velocity ecce' not in text and 'compute ecce' not in text, 'a minimisation: the force only')
    for what, runtype, settings in (('NPT', MD, dict(Ensemble='NPT')), ('stretching', MD, dict(Stretch=1)),
                                    ('relaxing the cell', 'Geometry', dict(RelaxCell='true'))):
        text, err = make(con(('Fixed', held)), runtype, **settings)
        check(not text and 'held fixed' in err, 'refused with ' + what, err or 'a deck')
    for what, group in (('every atom held', range(len(atoms))), ('an atom the structure lacks', [len(atoms)])):
        check(not make(con(('Fixed', group)))[0], 'refused: ' + what)


def frames(path):
    out = []
    for part in path.read_text().split('ITEM: ATOMS')[1:]:
        rows = [line.split() for line in part.split('ITEM:')[0].splitlines()[1:]]
        out.append({int(r[0]): tuple(map(float, r[2:5])) for r in rows})
    return out


def real(top, atoms, cell, held):
    lmp = shutil.which('lmp')
    if not lmp or not Path('/usr/share/lammps/potentials/Cu_mishin1.eam.alloy').exists():
        print('note  lmp or its copper potential is not installed: the decks only')
        return
    for name, runtype, settings in (('md', MD, dict(Temperature=300, TimeStep=2, Steps=8000, ThermoEvery=20, FrameEvery=1000)),
                                    ('min', 'Geometry', {})):
        text, err = deck(top / name, atoms, cell, runtype, con=con(('Fixed', held)), **dict(COPPER, **settings))
        code, log, out = run(lmp, top / name, text)
        if not check(code == 0, name + ': LAMMPS runs', (out + log)[-400:]):
            continue
        traj = frames(top / name / 'lammps.lammpstrj')
        moved = [max(sum((a - b) ** 2 for a, b in zip(traj[0][i], f[i])) ** .5 for f in traj for i in group)
                 for group in ([i + 1 for i in held], [i + 1 for i in range(len(atoms)) if i not in set(held)])]
        check(moved[0] == 0 and moved[1] > 0.001, '%s: %d held atoms stay, the others move' % (name, len(held)),
              'held %.5f, others %.5f A' % tuple(moved))
        print('      largest displacement: held %.5f, others %.5f A' % tuple(moved))
        if name == 'md':
            temps = [float(m[1]) for m in re.finditer(r'^\s*\d+\s+[\d.]+\s+([\d.]+)\s+-', log, re.M)]
            temps = temps[len(temps) // 4:]
            mean = sum(temps) / len(temps)
            sd = (sum((t - mean) ** 2 for t in temps) / len(temps)) ** .5
            print('      temperature of the others: %.1f K, fluctuation %.1f K, %d samples' % (mean, sd, len(temps)))
            check(len(temps) > 200 and abs(mean - 300) < 4, 'their temperature is 300 K', mean)


def main():
    top = Path(tempfile.mkdtemp(prefix='lammps-held-'))
    try:
        atoms, cell, held = slab()
        decks(top, atoms, cell, held)
        real(top, atoms, cell, held)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
