#!/usr/bin/env python3
"""ai.lammps: the decks it writes and what it refuses (#1173).

    tests/lammps/input_test.py [--update]

Each case's deck must equal golden/<case>.lmpin; --update rewrites them (read
the diff). The refusals must name what is missing. The Input Checker must find
nothing wrong with a deck, and find the damage in broken copies of it.
"""
import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import ARGON, PARSERS, Checker, deck, fcc    # noqa: E402

check = Checker()
MD, MIN = 'Molecular Dynamics', 'Geometry'
SMALL = fcc(['Ar'], 5.3, 1)
MIXED = fcc(['Ar', 'Kr'], 5.5, 1)
BOTH = ARGON + '; Kr 0.318 3.65'
# a along y, b along -x: a rotated, hexagonal cell
TURNED = [[0.0, 6.0, 0.0], [-5.196152423, -3.0, 0.0], [0.0, 0.0, 7.0]]

CASES = {
    'nve': (SMALL, MD, dict(LJParameters=ARGON, Ensemble='NVE', Temperature=60, TimeStep=2, Steps=500)),
    'nvt': (SMALL, MD, dict(LJParameters=ARGON, Ensemble='NVT', Temperature=60, ThermoEvery=50, FrameEvery=20)),
    'nvt-metal': (MIXED, MD, dict(LJParameters=BOTH, Units='metal', Ensemble='NVT', Temperature=60,
                                  Mixing='geometric', TailCorrection=0, Cutoff=8.5)),
    'npt': (SMALL, MD, dict(LJParameters=ARGON, Ensemble='NPT', Temperature=60, Pressure=100, CellShape='anisotropic')),
    'npt-metal': (SMALL, MD, dict(LJParameters=ARGON, Ensemble='NPT', Units='metal', Temperature=60, Pressure=100)),
    'min': (SMALL, MIN, dict(LJParameters=ARGON)),
    'min-cell-metal': (SMALL, MIN, dict(LJParameters=ARGON, Units='metal', RelaxCell=1, MinPressure=1000, Minimizer='sd')),
    'min-fire': (SMALL, MIN, dict(LJParameters=ARGON, Minimizer='fire', MaxSteps=50)),
    'molecule': (([('Ar', [0, 0, 0]), ('Ar', [3.8, 0, 0])], None), MIN, dict(LJParameters=ARGON)),
    'turned-cell': (([('Ar', [0, 0, 0]), ('Kr', [-1.0, 2.0, 3.5])], TURNED), MD, dict(LJParameters=BOTH, Ensemble='NVE')),
}
REFUSED = [
    ('no parameters for an element', MIXED, MD, dict(LJParameters=ARGON), 'no Lennard-Jones parameters for Kr'),
    ('no parameters at all', SMALL, MD, {}, 'no Lennard-Jones parameters for Ar'),
    ('an entry that is not three words', SMALL, MD, dict(LJParameters='Ar 0.238'), "'Ar 0.238' is not"),
    ('two entries for one element', SMALL, MD, dict(LJParameters='Ar 1 3; Ar 2 3'), 'two Lennard-Jones entries for Ar'),
    ('NPT without a cell', (SMALL[0], None), MD, dict(LJParameters=ARGON, Ensemble='NPT'), 'needs a periodic cell'),
    ('cell relaxation without a cell', (SMALL[0], None), MIN, dict(LJParameters=ARGON, RelaxCell=1), 'needs a periodic cell'),
    ('cell relaxation with fire', SMALL, MIN, dict(LJParameters=ARGON, RelaxCell=1, Minimizer='fire'), 'fire minimiser'),
    ('a dummy atom', ([('X', [0, 0, 0])], None), MIN, dict(LJParameters=ARGON), "'X' is not an element"),
    ('a left-handed cell', (SMALL[0], [[0, 5, 0], [5, 0, 0], [0, 0, 5]]), MD, dict(LJParameters=ARGON), 'left-handed'),
    ('an unknown ensemble', SMALL, MD, dict(LJParameters=ARGON, Ensemble='NVX'), "'NVX' is not offered"),
    ('a time step of zero', SMALL, MD, dict(LJParameters=ARGON, TimeStep=0), 'the time step must be'),
    ('half a step between energies', SMALL, MD, dict(LJParameters=ARGON, ThermoEvery='0.5'), "at least 1, not '0.5'"),
    ('no step between frames', SMALL, MD, dict(LJParameters=ARGON, FrameEvery='0'), "at least 1, not '0'"),
    ('steps with a fraction', SMALL, MD, dict(LJParameters=ARGON, Steps='100.5'), "at least 1, not '100.5'"),
    ('no step in a minimisation', SMALL, MIN, dict(LJParameters=ARGON, MaxSteps='0'), "at least 1, not '0'"),
    ('a negative seed', SMALL, MD, dict(LJParameters=ARGON, Seed='-3'), "at least 1, not '-3'"),
    ('a run type it has not', SMALL, 'Vibration', dict(LJParameters=ARGON), "unsupported runtype 'Vibration'"),
    ('no atoms', ([], None), MIN, dict(LJParameters=ARGON), 'no atoms'),
]


def verify(folder, text, atoms):
    path = Path(folder) / 'check.lmpin'
    path.write_text(text)
    proc = subprocess.run([sys.executable, str(PARSERS / 'verifyinput'), '-f', str(path), '-c', 'LAMMPS', '-a', str(atoms)],
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return proc.returncode, proc.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--update', action='store_true')
    update = ap.parse_args().update
    top = Path(tempfile.mkdtemp(prefix='lammps-input-'))
    try:
        for name, ((atoms, cell), runtype, settings) in CASES.items():
            text, err = deck(top / name, atoms, cell, runtype, **settings)
            golden = HERE / 'golden' / (name + '.lmpin')
            if text is not None and update:
                golden.write_text(text)
            want = golden.read_text() if golden.exists() else ''
            check(text is not None and text == want, 'deck ' + name, err or text)
            if text is not None:
                rc, out = verify(top / name, text, len(atoms))
                check(rc == 0 and 'BAD' not in out and 'UNSURE' not in out, 'the checker accepts ' + name, out)
        for what, (atoms, cell), runtype, settings, words in REFUSED:
            text, err = deck(top / re.sub(r'\W', '_', what), atoms, cell, runtype, **settings)
            check(text is None and words in err, 'refused: ' + what, err or text)

        good = (HERE / 'golden' / 'nve.lmpin').read_text()
        for what, bad, words in (
                ('an atom line lost', re.sub(r'(?m)^2 1 0\.0 .*\n', '', good), 'says 4 atoms and lists 3'),
                ('no run command', good.replace('run 500\n', ''), 'no run or minimize'),
                ('no quit', good.replace('\nquit\n', '\n'), 'no quit line'),
                ('no atoms', good.split('# ecce-data')[0], 'are missing')):
            rc, out = verify(top / 'nve', bad, 4)
            check(rc == 1 and words in out, 'the checker finds: ' + what, out)
        rc, out = verify(top / 'nve', good, 5)
        check(rc == 1 and 'the calculation has 5' in out, 'the checker compares with the calculation', out)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
