#!/usr/bin/env python3
"""LAMMPS Molecular on a machine with no GROMACS (#1550).

    tests/lammps/molecular_test.py

The environment ai.lammps and lmp run in has no GROMACS: PATH holds only
python3 and lmp, GMXLIB and GMXDATA are unset, and ECCE_GROMACS_SHARE is empty,
so the share folders of an installed GROMACS (/usr/share/gromacs/top) are not
looked in either.  The real parsers run, not a patched copy.  A water box, a
salt solution (Na+ and Cl- in TIP3P) and a box of n-decane are built in ECCE;
every force-field file read must come from ECCE's copy (third_party/gromacs-top);
the deck runs a few steps in lmp and every energy must be finite.  Where
/usr/share/gromacs/top exists, the deck made with GROMACS's own files must be
the same.  A force field that is nowhere stops the launch with a message naming
the file.  Exit 77 when lmp is missing (the rest is still checked).
"""
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import REPO, Checker, deck, run, thermo    # noqa: E402

PARSERS = REPO / 'scripts/parsers'
SHIPPED = (REPO / 'third_party/gromacs-top').resolve()
SYSTEM = Path('/usr/share/gromacs/top')
DECANE = REPO / 'data/client/examples/genchem/gases-liquids-solids/gromacs-decane-opls/1-dynamics'
LMP = shutil.which('lmp')
BOX = 'a box of molecules'
RUN = dict(Ensemble='NVE', Steps=20, ThermoEvery=10, Cutoff=9, TailCorrection=0)

# Run in the scrubbed environment: build the box as ai.lammps does and read its
# topology, noting every file md_forcefield reads (lines() is recursive through
# the module's own name, so the wrapper sees each include).
DUMP = r"""
import json, sys
from pathlib import Path
import md_forcefield, lammps_built
read, plain = [], md_forcefield.lines
def lines(path, defines):
    read.append(str(Path(str(path)).resolve()))
    return plain(path, defines)
md_forcefield.lines = lines
keys, folder, ff, water = json.loads(sys.argv[1])
lammps_built.box(keys, folder, ff, water)
md_forcefield.read_gromacs(str(Path(folder) / 'topol.top'))
print(json.dumps({'library': [str(d.resolve()) for d in md_forcefield.library() if d.is_dir()], 'read': read}))
"""


def scrubbed(tmp):
    """os.environ of a machine without GROMACS, lmp and python3 still reachable."""
    bin_ = tmp / 'bin'
    bin_.mkdir()
    (bin_ / 'python3').symlink_to(sys.executable)
    if LMP:
        (bin_ / 'lmp').symlink_to(LMP)
    env = {k: v for k, v in os.environ.items() if k not in ('GMXLIB', 'GMXDATA', 'GMXBIN', 'PYTHONPATH')}
    env.update(PATH=str(bin_), ECCE_HOME=str(REPO), ECCE_GROMACS_SHARE='')
    return env


def body(text):
    """The deck without the comment lines that name where the system came from."""
    return [l for l in text.splitlines() if not l.startswith(('# force field and atoms:', '# here:'))]


def decane(tmp):
    """decane.itp of the example and one molecule of its start structure beside it."""
    shutil.copy(str(DECANE / 'decane.itp'), str(tmp / 'decane.itp'))
    rows = (DECANE / 'start.gro').read_text().splitlines()
    (tmp / 'decane.gro').write_text('\n'.join(['decane', '32'] + rows[2:34] + ['   3.00000   3.00000   3.00000']) + '\n')
    return tmp / 'decane.itp'


def make(env, folder, settings):
    """ai.lammps's deck in ENV: (text or None, stderr)."""
    saved = dict(os.environ)
    os.environ.clear()
    os.environ.update(env)
    try:
        return deck(folder, [('O', [0, 0, 0])], None, 'Molecular Dynamics', theory='Molecular', **settings)
    finally:
        os.environ.clear()
        os.environ.update(saved)


def main():
    check = Checker()
    tmp = Path(tempfile.mkdtemp(prefix='ecce-lammps-molecular-')).resolve()
    try:
        env = scrubbed(tmp)
        for exe in ('gmx', 'gmx_mpi', 'gmx_d'):
            check(shutil.which(exe, path=env['PATH']) is None, 'no %s on the PATH' % exe)
        mol = decane(tmp)
        systems = [
            ('water', dict(BoxForceField='oplsaa', BoxWater='spce', BoxKind1='water', BoxN1=600)),
            ('salt', dict(BoxForceField='amber99sb-ildn', BoxWater='tip3p', BoxKind1='water', BoxN1=600,
                          BoxKind2='salt', BoxN2=6)),
            ('decane', dict(BoxForceField='oplsaa', BoxKind1='mol', BoxN1=30, BoxDensity=0.35, BoxMolecule1=mol)),
        ]
        for name, settings in systems:
            # which files the force field is read from
            folder = tmp / (name + '-files')
            folder.mkdir()
            keys = dict(KIND1=settings['BoxKind1'], KIND2=settings.get('BoxKind2', 'none'), AMOUNT='numbers',
                        SIZEBY='density', N1=str(settings['BoxN1']), N2=str(settings.get('BoxN2', 10)),
                        RHO=str(settings.get('BoxDensity', 1.0)), ATOM1='', ATOM2='',
                        MOL1=str(settings.get('BoxMolecule1', '')), MOL2='')
            p = subprocess.run([sys.executable, '-c', DUMP, json.dumps([keys, str(folder), settings['BoxForceField'],
                                                                         settings.get('BoxWater', 'spce')])],
                               cwd=str(tmp), env=dict(env, PYTHONPATH=str(PARSERS)),
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
            if check(p.returncode == 0, '%s: built and read without GROMACS' % name, p.stderr):
                got = json.loads(p.stdout)
                check(got['library'] == [str(SHIPPED)], '%s: the only force-field folder is ECCE\'s copy' % name,
                      got['library'])
                ff = [f for f in got['read'] if not f.startswith(str(folder.resolve()) + os.sep)
                      and not f.startswith(str(tmp) + os.sep)]
                check(any(f.endswith('.ff/forcefield.itp') for f in ff), '%s: forcefield.itp was read' % name,
                      got['read'])
                check(ff and all(f.startswith(str(SHIPPED) + os.sep) for f in ff),
                      '%s: every include from %s' % (name, SHIPPED), '\n'.join(ff))
            # the deck, and a short run
            text, err = make(env, tmp / name, dict(RUN, SystemSource=BOX, **settings))
            if not check(text is not None, '%s: deck written without GROMACS' % name, err):
                continue
            check('not as asked' not in text, '%s: every molecule packed' % name,
                  [l for l in text.splitlines() if 'not as asked' in l])
            if (SYSTEM / 'oplsaa.ff/forcefield.itp').is_file():
                other, err = make(dict(os.environ, ECCE_HOME=str(REPO)), tmp / (name + '-gromacs'),
                                  dict(RUN, SystemSource=BOX, **settings))
                if check(other is not None, '%s: deck with %s' % (name, SYSTEM), err):
                    mine, theirs = body(text), body(other)
                    check(mine == theirs, '%s: the same deck from ECCE\'s copy and from %s' % (name, SYSTEM),
                          next((a + ' | ' + b for a, b in zip(mine, theirs) if a != b),
                               'lengths %d, %d' % (len(mine), len(theirs))))
            if not LMP:
                continue
            saved = dict(os.environ)
            os.environ.clear()
            os.environ.update(env)
            try:
                code, log, out = run(str(Path(env['PATH']) / 'lmp'), tmp / name, text)
            finally:
                os.environ.clear()
                os.environ.update(saved)
            rows = thermo(log)
            if check(code == 0 and len(rows) >= 2, '%s: lmp runs %d steps' % (name, RUN['Steps']), out[-800:]):
                bad = [(r.get('Step'), k, v) for r in rows for k, v in r.items() if not math.isfinite(v)]
                check(not bad and 'PotEng' in rows[0], '%s: finite energies, PotEng %.4f to %.4f kcal/mol'
                      % (name, rows[0].get('PotEng', float('nan')), rows[-1].get('PotEng', float('nan'))), bad)
        # a force field that is nowhere: no deck, and the message names the file
        missing = tmp / 'missing'
        missing.mkdir()
        (missing / 'topol.top').write_text('#include "nosuch.ff/forcefield.itp"\n[ system ]\nx\n[ molecules ]\nSOL 1\n')
        text, err = make(env, tmp / 'missing-deck', dict(RUN, PreparedSystem=missing))
        check(text is None and 'nosuch.ff/forcefield.itp' in err, 'a missing force-field file is named', err)
        check('install gromacs' not in err.lower(), 'the message does not ask for GROMACS', err)
        if not LMP:
            print('SKIP: lmp (LAMMPS) is not installed; decks and includes were checked, no run')
            return check.finish() or 77
        return check.finish()
    finally:
        shutil.rmtree(str(tmp), ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
