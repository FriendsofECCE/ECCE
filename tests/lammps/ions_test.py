#!/usr/bin/env python3
"""Ions for a mineral built in ECCE (#1548): waters swapped for ions on the client.

    tests/lammps/ions_test.py

A kaolinite slab with four Mg for Al (charge -4) under a water slab is typed by
lammps_built.mineral() with ions asked.  Checked against rules written out
here, not against md_ions: the number of waters left, every ion at least RMIN
from the mineral and from the other ions (minimum image, brute force over the
27 neighbour cells), each ion kind in one run of conf.gro and of [ molecules ],
the total charge zero.  Where gmx exists, `gmx genion` on the same mineral
(before the ions) gives the counts md_ions.counts must reproduce.  Exit 77
when gmx is missing (the rest was still checked).
"""
import itertools
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
GMX = shutil.which('gmx')
RMIN = 0.6
MDP = 'integrator = md\nnsteps = 0\ncutoff-scheme = Verlet\nrvdw = 0.8\nrcoulomb = 0.8\n'


def slab():
    """Kaolinite 4x2x1 with 4 Al -> Mg and a 36 A water slab above it."""
    from systems import readPdb, repeat
    atoms, cell = repeat(*readPdb(REPO / 'third_party/minff/unit_cells/Kaolinite_GII_0.0487.pdb'), n=(4, 2, 1))
    atoms = [(s, list(r)) for s, r in atoms]
    for i in [i for i, (s, _) in enumerate(atoms) if s == 'Al'][::7][:4]:
        atoms[i] = ('Mg', atoms[i][1])
    top = max(r[2] for _, r in atoms)
    nx, ny = 6, 5
    for layer in range(12):
        for i in range(nx):
            for j in range(ny):
                x = (i + 0.5 * (layer % 2) + 0.25) * cell[0][0] / nx + (j + 0.25) * cell[1][0] / ny
                y = (j + 0.25) * cell[1][1] / ny
                z = top + 3.2 + 3.0 * layer
                atoms += [('O', [x, y, z]), ('H', [x + 0.76, y + 0.59, z]), ('H', [x - 0.76, y + 0.59, z])]
    return atoms, [cell[0], cell[1], [cell[2][0], cell[2][1], cell[2][2] + 3.2 + 3.0 * 12 + 1.0]]


def read_gro(path):
    rows = Path(path).read_text().splitlines()
    n = int(rows[1])
    atoms = [(r[5:10].strip(), r[10:15].strip(), [float(r[20 + 8 * k:28 + 8 * k]) for k in range(3)]) for r in rows[2:2 + n]]
    v = [float(x) for x in rows[2 + n].split()] + [0.0] * 6
    box = [[v[0], v[3], v[4]], [v[5], v[1], v[6]], [v[7], v[8], v[2]]]   # rows a, b, c
    return atoms, box


def molecules(path):
    out, on = [], False
    for line in Path(path).read_text().splitlines():
        s = line.split(';')[0].strip()
        if s.startswith('['):
            on = s.strip('[] ') == 'molecules'
        elif on and s:
            out.append((s.split()[0], int(s.split()[1])))
    return out


def itp_charge(path):
    q, on = 0.0, False
    for line in Path(path).read_text().splitlines():
        s = line.split(';')[0].strip()
        if s.startswith('['):
            on = s.strip('[] ') == 'atoms'
        elif on and s and s[0] != '#':
            q += float(s.split()[6])
    return q


def min_image(a, b, box):
    """Shortest distance between a and b over the 27 neighbouring cells."""
    d = [x - y for x, y in zip(a, b)]
    best = 1e9
    for i, j, k in itertools.product((-2, -1, 0, 1, 2), repeat=3):
        v = [d[m] + i * box[0][m] + j * box[1][m] + k * box[2][m] for m in range(3)]
        best = min(best, math.sqrt(sum(x * x for x in v)))
    return best


def check_placement(check, name, folder, nsol0, n_pos, n_neg, rmin):
    atoms, box = read_gro(folder / 'conf.gro')
    mols = molecules(folder / 'topol.top')
    names = [m for m, _ in mols]
    check(len(set(names)) == len(names) and names[-1] == 'SOL' and names[0] == 'MIN',
          '%s: each molecule once, MIN first, SOL last' % name, mols)
    count = dict(mols)
    check(count.get('Na', 0) == n_pos and count.get('Cl', 0) == n_neg and count['SOL'] == nsol0 - n_pos - n_neg,
          '%s: %d Na, %d Cl, SOL %d' % (name, n_pos, n_neg, nsol0 - n_pos - n_neg), mols)
    # conf.gro runs as [ molecules ] lists them
    order = []
    for res, _, _ in atoms:
        if not order or order[-1] != res:
            order.append(res)
    kinds = [k for k, _ in itertools.groupby(order)]
    check(kinds == names, '%s: conf.gro runs in the order of [ molecules ]' % name, kinds)
    ions = [(r, p) for r, a, p in atoms if r in ('Na', 'Cl')]
    solute = [p for r, a, p in atoms if r not in ('SOL', 'Na', 'Cl')]
    worst = 1e9
    for i, (_, p) in enumerate(ions):
        for q in solute + [x for _, x in ions[:i]]:
            worst = min(worst, min_image(p, q, box))
    check(worst >= rmin - 1e-3, '%s: ions at least %g nm from the mineral and each other (closest %.3f)' % (name, rmin, worst))
    q = itp_charge(folder / 'min.itp') + n_pos - n_neg
    check(abs(q) < 1e-4 or n_pos + n_neg == 0, '%s: total charge %g' % (name, q))


def genion(check, folder, conc, neutral, pname='Na', pq=1, nname='Cl', nq=-1):
    """(Na, Cl) that gmx genion adds to the mineral in FOLDER."""
    work = Path(tempfile.mkdtemp(prefix='ecce-genion-', dir=str(folder.parent)))
    shutil.copytree(str(folder), str(work / 'm'))
    w = work / 'm'
    (w / 'ions.mdp').write_text(MDP)
    run = lambda *a, **k: subprocess.run(a, cwd=str(w), stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                         universal_newlines=True, **k)
    g = run(GMX, 'grompp', '-f', 'ions.mdp', '-c', 'conf.gro', '-p', 'topol.top', '-o', 'ions.tpr', '-maxwarn', '9')
    if not check(g.returncode == 0, 'gmx grompp reads the mineral topology', g.stdout[:1500]):
        return None
    args = [GMX, 'genion', '-s', 'ions.tpr', '-o', 'out.gro', '-p', 'topol.top', '-pname', pname, '-pq', str(pq), '-nname', nname, '-nq', str(nq)]
    if neutral:
        args.append('-neutral')
    if conc:
        args += ['-conc', str(conc)]
    r = subprocess.run(args, cwd=str(w), input='SOL\n', stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       universal_newlines=True)
    if not check(r.returncode == 0, 'gmx genion runs (conc %s, neutral %s)' % (conc, neutral), r.stdout[-600:]):
        return None
    count = dict(molecules(w / 'topol.top'))
    return count.get(pname, 0), count.get(nname, 0)


def main():
    tmp = Path(tempfile.mkdtemp(prefix='ecce-lammps-ions-')).resolve()
    try:
        os.environ['ECCE_HOME'] = str(REPO)
        sys.path[:0] = [str(HERE), str(REPO / 'scripts/parsers')]
        from systems import Checker
        import lammps_built
        import md_ions
        check = Checker()
        atoms, cell = slab()
        nsol0 = len(lammps_built.waters(atoms))

        bare = tmp / 'bare'
        bare.mkdir()
        said0, _ = lammps_built.mineral(atoms, cell, bare)
        qtot = json.loads((bare / 'minff.json').read_text())['total_charge']
        check(abs(qtot + 4) < 1e-3 and '+ ' not in said0, 'no ions asked: nothing added, deck text as before (charge %g)' % qtot, said0)
        vol = md_ions.volume((bare / 'conf.gro').read_text().splitlines()[-1])

        cases = [('neutralise', 'to neutralise', 0.0), ('salt 0.4', 'to neutralise, with salt', 0.4)]
        for name, ions, conc in cases:
            folder = tmp / name.replace(' ', '')
            folder.mkdir()
            said, warn = lammps_built.mineral(atoms, cell, folder, ions=ions, salt=conc, distance=RMIN)
            want = md_ions.counts(qtot, vol, conc, 1, -1, True)
            print('   ', said)
            check(not warn and '+ %d Na, %d Cl %s' % (want[0], want[1], ions) in said, '%s: the deck text says what was added' % name, said)
            check_placement(check, name, folder, nsol0, want[0], want[1], RMIN)
            if GMX:
                got = genion(check, bare, conc, True)
                if got:
                    check(got == want, '%s: gmx genion adds Na, Cl = %s, md_ions.counts says %s (V = %.3f nm3)' % (name, got, want, vol))
        if GMX:
            # the arithmetic away from this system: charge, salt and neutral switched freely
            for conc, neutral, ion in ((0.4, False, ('Na', 1, 'Cl', -1)), (1.0, True, ('Na', 1, 'Cl', -1)),
                                       (0.0, True, ('Ca', 2, 'Cl', -1)), (0.3, True, ('Ca', 2, 'Cl', -1)),
                                       (0.3, True, ('K', 1, 'F', -1))):
                got = genion(check, bare, conc, neutral, *ion)
                want = md_ions.counts(qtot, vol, conc, ion[1], ion[3], neutral)
                if got:
                    check(got == want, 'genion, %s: conc %g, neutral %s: %s, md_ions.counts says %s' % (ion[0] + '/' + ion[2], conc, neutral, got, want))

        # the whole route, ai.lammps, and a divalent cation
        from systems import deck
        text, err = deck(tmp / 'deck', atoms, cell, 'Molecular Dynamics', theory='Molecular',
                         SystemSource='the structure shown, as a mineral (MINFF)', MineralIons='to neutralise',
                         MineralCation='Ca', Ensemble='NVE', Steps=2, ThermoEvery=1, Cutoff=8, TailCorrection=0)
        check(text is not None and '+ 2 Ca, 0 Cl to neutralise' in text, 'ai.lammps: 2 Ca neutralise -4, said in the deck', err)
        if GMX:
            g = tmp / 'neutralise'
            (g / 'ions.mdp').write_text(MDP)
            r = subprocess.run([GMX, 'grompp', '-f', str(g / 'ions.mdp'), '-c', str(g / 'conf.gro'), '-p', str(g / 'topol.top'),
                                '-o', str(g / 'check.tpr')], cwd=str(g), stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               universal_newlines=True)
            check(r.returncode == 0 and 'non-zero total charge' not in r.stdout, 'gmx grompp reads the system with its ions, neutral',
                  r.stdout[:1200])
        # too few waters: the message names the distance
        folder = tmp / 'far'
        folder.mkdir()
        try:
            lammps_built.mineral(atoms, cell, folder, ions='to neutralise', distance=9.0)
            check(False, 'a distance no water meets is refused')
        except lammps_built.BuildError as exc:
            check('Minimum ion distance' in str(exc) and '9' in str(exc), 'a distance no water meets is refused, naming it', exc)
        # reproducible
        a, b = tmp / 'again', tmp / 'again2'
        a.mkdir(), b.mkdir()
        lammps_built.mineral(atoms, cell, a, ions='to neutralise')
        lammps_built.mineral(atoms, cell, b, ions='to neutralise')
        check((a / 'conf.gro').read_text() == (b / 'conf.gro').read_text(), 'the same ions every time')
        if not GMX:
            print('SKIP: gmx is not installed; the genion comparison was not made')
            return check.finish() or 77
        return check.finish()
    finally:
        shutil.rmtree(str(tmp), ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
