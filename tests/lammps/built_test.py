#!/usr/bin/env python3
"""LAMMPS Molecular with its system built in ECCE, no GROMACS anywhere (#1550).

    tests/lammps/built_test.py

With no gmx on the PATH, GMXLIB and GMXDATA unset and GROMACS's share folders
hidden, ai.lammps builds a water box, a salt solution, a small organic liquid
(n-decane) and a mineral with water, and writes the deck.  The same topol.top
and conf.gro, read as a prepared folder (the GROMACS-folder route), must give
the same deck apart from the comment naming the source.  Where lmp exists, both
decks run a few steps and the potential energies must agree to 1e-6 kcal/mol
relative: they are the same numbers, so anything more is a bug.  Exit 77 when
lmp is missing (the decks were still checked).
"""
import os
import shutil
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
DECANE = REPO / 'data/client/examples/genchem/gases-liquids-solids/gromacs-decane-opls/1-dynamics'
LMP = shutil.which('lmp')
FOLDER = 'a GROMACS run folder'
BOX, MINERAL = 'a box of molecules', 'the structure shown, as a mineral (MINFF)'
RUN = dict(Ensemble='NVE', Steps=4, ThermoEvery=2, Cutoff=9, TailCorrection=0)


def hide_gromacs(tmp):
    """A copy of the parsers that cannot see an installed GROMACS; the
    environment of this process (and so of ai.lammps) without one."""
    tools = tmp / 'parsers'
    shutil.copytree(str(REPO / 'scripts/parsers'), str(tools), ignore=shutil.ignore_patterns('__pycache__'))
    for name in ('md_forcefield.py', 'gmx_beads.py'):
        f = tools / name
        text = f.read_text()
        for d in ('/usr/local/gromacs/share/gromacs/top', '/usr/share/gromacs/top'):
            text = text.replace(d, '/nonexistent')
        f.write_text(text)
    (tmp / 'empty').mkdir()
    for k in ('GMXLIB', 'GMXDATA'):
        os.environ.pop(k, None)
    os.environ.update(PATH=str(tmp / 'empty'), ECCE_HOME=str(REPO), ECCE_TEST_PARSERS_DIR=str(tools))
    return tools


def decane(tmp):
    """decane.itp of the example and one molecule of its start structure beside it."""
    shutil.copy(str(DECANE / 'decane.itp'), str(tmp / 'decane.itp'))
    rows = (DECANE / 'start.gro').read_text().splitlines()
    (tmp / 'decane.gro').write_text('\n'.join(['decane', '32'] + rows[2:34] + ['   3.00000   3.00000   3.00000']) + '\n')
    return tmp / 'decane.itp'


def kaolinite_with_water():
    from systems import readPdb, repeat
    atoms, cell = repeat(*readPdb(REPO / 'third_party/minff/unit_cells/Kaolinite_GII_0.0487.pdb'), n=(4, 2, 1))
    top = max(r[2] for _, r in atoms)
    for i in range(4):
        x, y = 2.0 + 5.0 * i, 4.0
        atoms += [('O', [x, y, top + 3.0]), ('H', [x + 0.8, y + 0.5, top + 3.0]), ('H', [x - 0.8, y + 0.5, top + 3.0])]
    return atoms, [cell[0], cell[1], [cell[2][0], cell[2][1], cell[2][2] + 12.0]]


def body(text):
    """The deck without the comment that names where the system came from."""
    return [l for l in text.splitlines()
            if not l.startswith(('# force field and atoms:', '# here:', '# the folder has no .mdp file'))]


def main():
    tmp = Path(tempfile.mkdtemp(prefix='ecce-lammps-built-')).resolve()
    try:
        tools = hide_gromacs(tmp)
        sys.path[:0] = [str(HERE), str(tools)]
        from systems import Checker, deck, run, thermo
        import lammps_built
        check = Checker()
        mol = decane(tmp)
        systems = [
            ('water', dict(BoxForceField='oplsaa', BoxWater='spce', BoxKind1='water', BoxN1=600)),
            ('salt', dict(BoxForceField='amber99sb-ildn', BoxWater='tip3p', BoxKind1='water', BoxN1=600,
                          BoxKind2='salt', BoxN2=6)),
            ('decane', dict(BoxForceField='oplsaa', BoxKind1='mol', BoxN1=30, BoxDensity=0.35, BoxMolecule1=mol)),
        ]
        atoms, cell = kaolinite_with_water()
        for name, settings in systems + [('kaolinite', {})]:
            source = MINERAL if name == 'kaolinite' else BOX
            given = (atoms, cell) if name == 'kaolinite' else ([('O', [0, 0, 0])], None)
            text, err = deck(tmp / name, *given, 'Molecular Dynamics', theory='Molecular', SystemSource=source,
                             **dict(RUN, **settings))
            if not check(text is not None, '%s: built and written without GROMACS' % name, err):
                continue
            check('not as asked' not in text, '%s: every molecule packed' % name,
                  [l for l in text.splitlines() if 'not as asked' in l])
            # the same files, read as a prepared folder
            folder = tmp / (name + '-files')
            folder.mkdir()
            if name == 'kaolinite':
                lammps_built.mineral([(s, list(r)) for s, r in atoms], cell, folder)
            else:
                keys = dict(KIND1=settings['BoxKind1'], KIND2=settings.get('BoxKind2', 'none'), AMOUNT='numbers',
                            SIZEBY='density', N1=str(settings['BoxN1']), N2=str(settings.get('BoxN2', 10)),
                            RHO=str(settings.get('BoxDensity', 1.0)), ATOM1='', ATOM2='',
                            MOL1=str(settings.get('BoxMolecule1', '')), MOL2='')
                lammps_built.box(keys, folder, settings['BoxForceField'], settings.get('BoxWater', 'spce'))
            other, err = deck(tmp / (name + '-folder'), *given, 'Molecular Dynamics', theory='Molecular',
                              SystemSource=FOLDER, PreparedSystem=folder, PreparedCutoffs='those given below',
                              **dict(RUN, **{k: v for k, v in settings.items() if not k.startswith('Box')}))
            if not check(other is not None, '%s: the same files as a prepared folder' % name, err):
                continue
            mine, theirs = body(text), body(other)
            check(mine == theirs, '%s: the same deck by both routes' % name,
                  next((a + ' | ' + b for a, b in zip(mine, theirs) if a != b), 'lengths %d, %d' % (len(mine), len(theirs))))
            if not LMP:
                continue
            energies = []
            for where, deck_text in ((tmp / name, text), (tmp / (name + '-folder'), other)):
                code, log, out = run(LMP, where, deck_text)
                rows = thermo(log)
                if not check(code == 0 and rows, '%s: lmp runs %s' % (name, where.name), out[-800:]):
                    break
                energies.append(rows[0]['PotEng'])
            if len(energies) == 2:
                a, b = energies
                check(abs(a - b) <= 1e-6 * max(1.0, abs(a)), '%s: the same energy, %.6f and %.6f kcal/mol' % (name, a, b))
        # a force field file that is nowhere: no input, and the message names it
        bad = tmp / 'bad'
        bad.mkdir()
        (bad / 'topol.top').write_text('#include "nosuch.ff/forcefield.itp"\n[ system ]\nx\n[ molecules ]\nSOL 1\n')
        text, err = deck(tmp / 'missing', [('O', [0, 0, 0])], None, 'Molecular Dynamics', theory='Molecular',
                         PreparedSystem=bad, **RUN)
        check(text is None and 'nosuch.ff/forcefield.itp' in err, 'a missing force field file is named', err)
        if not LMP:
            print('SKIP: lmp (LAMMPS) is not installed; the decks were checked, no run')
            return check.finish() or 77
        return check.finish()
    finally:
        shutil.rmtree(str(tmp), ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
