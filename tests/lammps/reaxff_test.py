#!/usr/bin/env python3
"""LAMMPS' ReaxFF theory (#1177): the deck, its refusals, the Input Checker's
rules, the list of force fields against the files of an installed LAMMPS, the
species parser, and the job step with the real program.

A LAMMPS without the REAXFF package (Debian's) must end with ECCE's message.
There the rest of the deck is run with a Lennard-Jones term in place of
ReaxFF: that tests the data file, units, ensemble and output, not ReaxFF.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import PARSERS, REPO, Checker, deck      # noqa: E402
sys.path.insert(0, str(PARSERS))
import lammps_reaxff                                  # noqa: E402

check = Checker()
MD, MIN = 'Molecular Dynamics', 'Geometry'
FOLDER = Path('/usr/share/lammps/potentials')
CELL = [[12.0, 0, 0], [0, 12.0, 0], [0, 0, 12.0]]


def gas():
    """16 H2 and 8 O2 on a grid of 24 places: 48 atoms."""
    atoms = []
    for n in range(24):
        x, y, z = 1.5 + 4 * (n % 3), 1.5 + 4 * (n // 3 % 3), 1.5 + 4 * (n // 9)
        s, d = ('O', 1.21) if n % 3 == 2 else ('H', 0.74)
        atoms += [(s, [x, y, z]), (s, [x + d, y, z])]
    return atoms, CELL


# A made-up force field in the file format: A and B bond, S is listed only.
def fake(element='H'):
    atom = ['  1.0 2.0 3.0 4.0'] * 3
    return '\n'.join(['Made-up test file, no force field', ' 2 ! general', ' 50.0 ! one', ' 9.5 ! two',
                      ' 3 ! atoms', 'x', 'x', 'x', ' %s 1.0 2.0' % element] + atom + [' O 1.0 2.0'] + atom + [' S 1.0 2.0'] + atom +
                     [' 2 ! Nr of bonds', 'x', ' 1 1 1.0', ' 1.0', ' 1 2 1.0', ' 1.0', '']) + '\n'


def verify(folder, text, atoms=48):
    path = Path(folder) / 'check.lmpin'
    path.write_text(text)
    proc = subprocess.run([sys.executable, str(PARSERS / 'verifyinput'), '-f', str(path), '-c', 'LAMMPS', '-a', str(atoms)],
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return proc.stdout


def job(folder, text, **extra):
    """(exit status, log) of the deck through gensub's job script."""
    user = folder / 'user'
    (user / '.ECCE').mkdir(parents=True)
    (user / '.ECCE/CONFIG.localhost').write_text('LAMMPS: %s\n' % shutil.which('lmp'))
    (folder / 'lammps.lmpin').write_text(text)
    env = dict(os.environ, ECCE_HOME=str(REPO), HOME=str(user), ECCE_REALUSERHOME=str(user), OMP_NUM_THREADS='1', **extra)
    made = subprocess.run([sys.executable, str(REPO / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell', '-c', 'LAMMPS',
                           '-r', str(folder), '-i', 'lammps.lmpin', '-o', 'lammps.lmpout', '-f', 'submit__lammps'],
                          cwd=str(folder), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    run = subprocess.run(['nice', '-n', '19', 'sh', 'submit__lammps'], cwd=str(folder), env=env,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = folder / 'lammps.lmpout'
    return run.returncode, log.read_text(errors='replace') if log.exists() else (made.stdout + run.stdout).decode()


def runs(top, text):
    rc, log = job(top / 'nofile', text.replace('ffield.reax.cho', 'ffield.reax.none'))
    check('ffield.reax.none is not on this machine' in log and 'LAMMPS (' not in log,
          'a missing potential file stops the job before LAMMPS', log[-1500:])
    if not (FOLDER / 'ffield.reax.cho').exists():
        return
    rc, log = job(top / 'real', text)
    check((top / 'real/ffield.reax.cho').exists(), 'the job finds the file in LAMMPS\' folder')
    if 'REAXFF package which is not enabled' not in log:
        check(re.search(r'(?m)^quit', log) and 'ERROR' not in log, 'the ReaxFF run ends normally', log[-1500:])
        path = top / 'real/lammps.species'
        species = path.read_text() if path.exists() else ''
        check('H2' in species and 'O2' in species, 'LAMMPS writes the molecules', species[:300])
        return
    print('note  this lmp has no REAXFF: the ReaxFF run itself is NOT tested')
    check('ECCE: the LAMMPS on this machine' in log and 'PKG_REAXFF=yes' in log,
          'a LAMMPS without REAXFF ends with what to do', log[-1500:])
    other = re.sub(r'(?m)^pair_style reaxff.*', 'pair_style lj/cut 5.0', text)
    other = re.sub(r'(?m)^pair_coeff .*', 'pair_coeff * * 0.05 1.0', other)
    other = re.sub(r'(?m)^fix (charges|species|bonds) .*\n', '', other)
    rc, log = job(top / 'lj', other)
    check(re.search(r'(?m)^quit', log) and 'ERROR' not in log and (top / 'lj/ecce-parse-traj.txt').exists(),
          'the rest of the deck runs (with Lennard-Jones in place of ReaxFF)', log[-1500:])


def main():
    top = Path(tempfile.mkdtemp(prefix='lammps-reaxff-'))
    known = lammps_reaxff.known()
    label = {n: lammps_reaxff.label(e) for n, e in known.items()}
    cho = label['ffield.reax.cho']
    own = top / 'my field.reax'
    own.write_text(fake())
    try:
        atoms, cell = gas()
        text, err = deck(top / 'nvt', atoms, cell, MD, theory='ReaxFF', Potential=cho, Steps=200, FrameEvery=20,
                         Units='metal', TimeStep=1.0, Temperature=1000)
        check(text is not None, 'the deck is written', err)
        for line in ('units real', 'atom_style charge', 'pair_coeff * * ffield.reax.cho H O', 'timestep 0.25',
                     'pair_style reaxff NULL safezone 1.6 mincap 100', 'run 200',
                     'fix charges all qeq/reaxff 1 0.0 10.0 1.0e-6 reaxff maxiter 400',
                     'fix species all reaxff/species 1 1 20 lammps.species',
                     'fix bonds all reaxff/bonds 20 lammps.bonds'):
            check('\n' + line + '\n' in text, 'the deck has: ' + line, text[:1500])
        check('Bonds' not in text and 'ecce-file' not in text, 'no bonds, and no copy of LAMMPS\' own file')
        rows = [l.split() for l in text.split('Atoms # charge\n\n')[1].split('# ecce-data end')[0].splitlines()]
        check(len(rows) == 48 and all(r[2] == '0.0' for r in rows), 'every charge starts at zero')
        out = verify(top, text)
        check('BAD' not in out and 'UNSURE' not in out, 'the checker accepts the deck', out)
        for what, bad, words in (
                ('no charge equilibration', re.sub(r'(?m)^fix charges.*\n', '', text), 'no fix qeq/reaxff'),
                ('metal units', text.replace('units real', 'units metal'), 'needs units real'),
                ('a long time step', text.replace('timestep 0.25', 'timestep 1'), 'too long for ReaxFF')):
            check(words in verify(top, bad), 'the checker finds ' + what, verify(top, bad))
        mini, err = deck(top / 'min', atoms, cell, MIN, theory='ReaxFF', Potential=cho)
        check(mini and '\nminimize ' in mini and 'reaxff/species' not in mini, 'a minimisation, without species', err)
        lg, err = deck(top / 'lg', atoms, cell, MD, theory='ReaxFF', Potential=label['ffield.reax.lg'])
        check(lg and 'lgvdw yes' in lg, 'the lg file gets its dispersion keyword', err)
        mine, err = deck(top / 'own', atoms, cell, MD, theory='ReaxFF', Potential=lammps_reaxff.OWN, PotentialFile=own)
        check(mine and '# ecce-file begin my_field.reax\n' + fake() + '# ecce-file end' in mine and
              '# no bond parameters: O-O' in mine, 'the user\'s file is in the deck', err or mine)
        check('never bond to each other' in verify(top, mine or ''), 'the checker tells which pair cannot bond')
        for what, extra, settings, words in (
                ('no force field chosen', [], dict(), 'those with H, O: ffield.reax.cho'),
                ('an element the file lacks', [('Si', [6, 6, 6])], dict(Potential=cho), 'has no parameters for Si'),
                ('sulfur in lg, listed there without bonds', [('S', [6, 6, 6])], dict(Potential=label['ffield.reax.lg']), 'for S '),
                ('an own file that is not named', [], dict(Potential=lammps_reaxff.OWN), 'name your own'),
                ('an own file that is not one', [], dict(Potential=lammps_reaxff.OWN, PotentialFile=__file__), 'not a ReaxFF')):
            text2, err = deck(top / re.sub(r'\W', '_', what), atoms + extra, cell, MD, theory='ReaxFF', **settings)
            check(text2 is None and words in err, 'refused: ' + what, err or text2)

        choices = '|'.join([lammps_reaxff.CHOOSE] + list(label.values()) + [lammps_reaxff.OWN])
        dialog = REPO / 'scripts/codereg/lammpstheory'
        check('choices="%s"' % choices in dialog.with_suffix('.dlg').read_text(), 'the native dialog offers the list')
        python = dialog.with_suffix('.py').read_text()
        check(all('"%s"' % c in python for c in choices.split('|')), 'the Python dialog offers the list')
        if FOLDER.is_dir():
            for name, entry in known.items():
                found = lammps_reaxff.read((FOLDER / name).read_text(encoding='latin-1'))
                check(all(found[k] == entry[k] for k in ('elements', 'no_bond', 'lgvdw')), 'the list agrees with ' + name, found)

        (top / 'lammpsTimeStep').write_text('0.25\n')
        species = ('#  Timestep    No_Moles    No_Specs    H2    O2\n0\t12\t2\t8\t4\n'
                   '#  Timestep    No_Moles    No_Specs    H2    O2    H2O\n400\t11\t3\t6\t3\t2\n')
        out = subprocess.run([sys.executable, str(PARSERS / 'lammps.species'), str(top)], input=species,
                             stdout=subprocess.PIPE, universal_newlines=True).stdout
        check('2 3\nrowlabels:\n0 0.1\ncolumnlabels:\nH2 O2 H2O\nvalues:\n8 4 0\n6 3 2\n' in out, 'the species table', out)
        if shutil.which('lmp'):
            runs(top, text)
        else:
            print('note  no lmp: no run')
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
