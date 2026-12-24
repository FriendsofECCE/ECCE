#!/usr/bin/env python3
"""A clay with sodium and water between its layers, MINFF, in LAMMPS (#1482).

minff_topology.py describes the system for GROMACS with each of its water models;
the shared force field description takes it over. Every energy term and force is
compared with GROMACS (needs lmp and gmx). A deck of ai.lammps from the folder
keeps its energy. Without lmp only the written input is tested.
"""
import math
import random
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from molecules_test import check, compare, exact, forces, gromacs, lammps, mdp
from systems import REPO, deck, readPdb, repeat, run, thermo
from lammps_molecules import LammpsForceField, read_gro
from md_forcefield import KJ_PER_KCAL, read_gromacs, read_mdp

MODELS = ('opc3', 'spce', 'tip3p', 'tip3p-fb', 'opc', 'tip4pew', 'tip4p-fb')
CELL = 'Pyrophyllite_Lee_Guggenheim_1981_GII_0.071.pdb'


def structure():
    """The text of a .gro: 480 atoms of mineral with four Mg for Al, 4 Na, 140 waters."""
    atoms, cell = repeat(*readPdb(REPO / 'third_party/minff/unit_cells' / CELL), n=(4, 3, 1))
    aluminium = [i for i, (e, _) in enumerate(atoms) if e == 'Al']
    swapped = aluminium[::len(aluminium) // 4][:4]
    top = max(x[2] for _, x in atoms)
    cell[2][2] += 11.0
    rows = []

    def put(residue, name, number, x):
        rows.append('%5d%-5s%5s%5d' % (number, residue, name, len(rows) + 1) + ''.join('%8.3f' % (v / 10) for v in x))
    for i, (element, x) in enumerate(atoms):
        put('MIN', 'Mg' if i in swapped else element, 1, x)
    pick, number = random.Random(5), 1
    for k in range(3):
        for j in range(8):
            for i in range(6):
                o = [(i + 0.5) / 6 * cell[0][q] + (j + 0.5) / 8 * cell[1][q] + (0, 0, top + 2.9 + 3.2 * k)[q] for q in range(3)]
                number += 1
                if k == 1 and (i, j) in ((0, 0), (3, 2), (1, 5), (4, 6)):
                    put('Na', 'Na', number, o)
                    continue
                # Two directions at right angles: the bisector and H to H.
                u, w = ([pick.gauss(0, 1) for _ in range(3)] for _ in range(2))
                u = [q / math.hypot(*u) for q in u]
                along = sum(p * q for p, q in zip(u, w))
                w = [q - along * p for p, q in zip(u, w)]
                w = [q / math.hypot(*w) for q in w]
                put('SOL', 'OW', number, o)
                for side in (1, -1):
                    put('SOL', 'HW1' if side > 0 else 'HW2', number,
                        [o[q] + 0.5858 * u[q] + side * 0.7570 * w[q] for q in range(3)])
    a, b, c = cell
    box = [a[0], b[1], c[2], a[1], a[2], b[0], b[2], c[0], c[1]]
    return '\n'.join(['clay', '%5d' % len(rows)] + rows + [' '.join('%.5f' % (v / 10) for v in box)]) + '\n'


def main():
    lmp, gmx = shutil.which('lmp'), shutil.which('gmx')
    top = Path(tempfile.mkdtemp(prefix='ecce-clay-')).resolve()
    try:
        (top / 'clay.gro').write_text(structure())
        settings = mdp(**{'periodic-molecules': 'yes'})
        (top / 'x.mdp').write_text(settings)
        for water in MODELS:
            made = top / water
            done = subprocess.run([sys.executable, str(REPO / 'scripts/minff_topology.py'), 'system', str(top / 'clay.gro'),
                                   '-o', str(made), '--water', water], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  universal_newlines=True)
            if 'atomipy' in done.stdout and done.returncode:
                print('note  no atomipy: ' + done.stdout.strip()[-200:])
                return check.finish() or 77
            ff = read_gromacs(made / 'topol.top')
            field = LammpsForceField(ff, read_mdp(top / 'x.mdp'), accuracy=1e-8)
            wet = ff.molecules['SOL']
            check(dict(ff.system) == {'MIN': 1, 'Na': 4, 'SOL': 140} and len(field.shake_angles) == 1
                  and ('tip4p' in ' '.join(field.before)) == bool(wet.sites), water + ': read, with rigid water', field.before)
            if lmp and gmx:
                gro = made / 'conf.gro'
                if wet.sites:
                    gro = exact(gro, top / 'exact.gro', wet.sites[0].values[0])
                want, pull = gromacs(gmx, top, made / 'topol.top', gro, settings)
                got, there = lammps(lmp, top, field, gro)
                compare(water, field, want, got)
                forces(water, field, pull, there)
        text, err = deck(top / 'nve', [('O', [0, 0, 0])], None, 'Molecular Dynamics', theory='Molecular', PreparedSystem=top / 'opc',
                         Ensemble='NVE', Temperature=300, TimeStep=2, Steps=300, ThermoEvery=50, Cutoff=9, StageMinimise=1,
                         MaxSteps=200, StageEquilibrate=1, EquilibrationSteps=300)
        check(text and 'pppm/tip4p' in text and '904 atoms' in text and ' Mg' in text, 'a deck of the clay with OPC water', err)
        if lmp:
            code, log, out = run(lmp, top / 'nve', text)
            rows = thermo(log)[-6:]
            drift = KJ_PER_KCAL * (rows[-1]['TotEng'] - rows[0]['TotEng']) if code == 0 else 1e9
            check(rows[-1].get('Step') == 600 and abs(drift) < 15, 'the clay keeps its energy, 0.6 ps NVE', (drift, out[-500:]))
            print('drift %.2f kJ/mol, %.0f K' % (drift, rows[-1]['Temp']))
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
