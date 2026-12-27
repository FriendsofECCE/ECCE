#!/usr/bin/env python3
"""Cell changes "triclinic" on a cell with right angles: LAMMPS refuses the
tilt pressures of fix npt and fix box/relax on such a box, so the deck must
make the box one that may lean first.

    tests/lammps/cell_shape_test.py        (without lmp the decks only)
"""
import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from systems import ARGON, Checker, deck, fcc, run, thermo   # noqa: E402

check = Checker()
MD, MIN = 'Molecular Dynamics', 'Geometry'
CUBE = fcc(['Ar'], 5.4, 2)
# a along x, b in the xy plane at 60 degrees: already leaning
LEANING = (CUBE[0], [[10.8, 0, 0], [5.4, 9.353074, 0], [0, 0, 10.8]])
ARGS = dict(LJParameters=ARGON, Cutoff=5.0, CellShape='triclinic', ThermoEvery=10, FrameEvery=10)
CASES = {
    'npt': (CUBE, MD, dict(ARGS, Ensemble='NPT', Temperature=80, Pressure=100, Steps=50, TimeStep=2)),
    'equilibrate-npt': (CUBE, MD, dict(ARGS, Ensemble='NVT', StageEquilibrate=1, EquilibrationEnsemble='NPT',
                                       Temperature=80, Steps=30, TimeStep=2)),
    'relax': (CUBE, MIN, dict(ARGS, RelaxCell=1)),
}


def main():
    lmp = shutil.which('lmp')
    top = Path(tempfile.mkdtemp(prefix='ecce-lammps-shape-'))
    try:
        for name, ((atoms, cell), runtype, settings) in CASES.items():
            text, err = deck(top / name, atoms, cell, runtype, **settings)
            if not check(text, name + ': a deck', err):
                continue
            tri = text.find(' tri ')
            lean = text.find('\nchange_box all triclinic\n')
            check(0 < lean < text.index('\ndump trajectory') and lean < tri,
                  name + ': the box may lean before the dump and the tilt pressures', text[:2500])
            if lmp:
                rc, log, out = run(lmp, top / name, text)
                check(rc == 0 and thermo(log), name + ': LAMMPS runs it', (log or out)[-1200:])
        text, err = deck(top / 'leaning', LEANING[0], LEANING[1], MD, **CASES['npt'][2])
        check(text and ' tri ' in text and 'change_box' not in text,
              'a cell that already leans is left as it is', err or text[:2500])
        text, err = deck(top / 'nvt', CUBE[0], CUBE[1], MD, **dict(ARGS, Ensemble='NVT', Temperature=80))
        check(text and 'change_box' not in text, 'NVT with the setting left at triclinic: no change', err or text[:2500])
        if not lmp:
            print('lmp not found: the decks only')
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
