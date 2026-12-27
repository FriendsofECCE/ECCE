#!/usr/bin/env python3
"""ai.lammps with the theory Molecular (#1482): the folder of a GROMACS Prepare
becomes a whole deck. The topology with its includes gives the same force
field as grompp's expanded one, step 0 has GROMACS' stored energies, 1000 steps
NVT with rigid water keep the temperature, a restart goes on where it ended.
A peptide in water keeps its energy at 2 fs; water keeps its density at 1 bar."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from systems import PARSERS, REPO, Checker, deck, run, thermo    # noqa: E402

sys.path.insert(0, str(PARSERS))
import lammps_check    # noqa: E402
import lammps_job    # noqa: E402
import md_forcefield    # noqa: E402

FIXTURES = Path(__file__).parent / 'fixtures/molecules'
CAGE = REPO / 'data/client/examples/computational/gromacs/gromacs-trpcage/1-prepare'
MD, MIN = 'Molecular Dynamics', 'Geometry'
OTHER = [('O', [0, 0, 0])], None       # what the calculation shows; not used
KCAL = 4.184
check = Checker()


def make(folder, runtype, where, **settings):
    return deck(folder, *OTHER, runtype, theory='Molecular', PreparedSystem=where, **settings)


def system(top, name, extra=''):
    """A folder as a finished GROMACS run leaves it."""
    folder = top / ('gmx-' + name + ('-x' if extra else ''))
    folder.mkdir()
    text = (FIXTURES / (name + '.top')).read_text()
    (folder / 'topol.top').write_text(text.replace('[ system ]', extra + '[ system ]', 1))
    shutil.copy(str(FIXTURES / (name + '.gro')), str(folder / 'confout.gro'))
    return folder


def refusals(top):
    water = system(top, 'water')
    empty = top / 'empty'
    empty.mkdir()
    lost = top / 'lost'
    lost.mkdir()
    (lost / 'topol.top').write_text('#include "nowhere.ff/forcefield.itp"\n')
    other = top / 'other'
    other.mkdir()
    shutil.copy(str(water / 'topol.top'), str(other))
    shutil.copy(str(FIXTURES / 'decane.gro'), str(other))
    for name, where, said in (
            ('no folder named', '', 'name the folder'), ('a folder without a topology', empty, 'no GROMACS topology'),
            ('a force field that is not here', lost, 'nowhere.ff/forcefield.itp, a force field file'), ('another structure', other, 'no .gro structure'),
            ('a torsion map that is not there', system(top, 'tryptophan', '[ cmap ]\n1 2 3 4 5 1\n'), 'no torsion map (CMAP)'),
            ('a site on three-site water', system(top, 'water', '[ virtual_sites3 ]\n4 1 2 3 1 0.1 0.1\n'), 'this one has 3'),
            ('position restraints', system(top, 'decane', '[ position_restraints ]\n1 1 1000 1000 1000\n'), 'position restraints')):
        text, err = make(top / ('no-' + re.sub(r'\W', '-', name)), MIN, where)
        check(text is None and said in err, 'refused: ' + name, err)


def charmm(top, lmp):
    """CHARMM27 with torsion maps: the energy, dynamics and a restart, which
    has to be given the maps and the hybrid's coefficients again."""
    peptide = system(top, 'peptide')
    text, err = make(top / 'maps', MD, peptide, Ensemble='NVE', Temperature=300, TimeStep=2, Steps=300, ThermoEvery=50,
                     StageMinimise=1, MaxSteps=100, StageEquilibrate=1, EquilibrationSteps=300, WriteRestart=1)
    check(text and 'fix cmap all cmap lammps.cmap' in text, 'a deck with torsion maps', err)
    (top / 'maps/files').mkdir()
    done = subprocess.run(['sh', '-c', 'lmp=lmp\n' + lammps_job.POTENTIAL.replace('@inFile@', '../lammps.lmpin') + 'echo "$lmpMissing"; ls'],
                          cwd=str(top / 'maps/files'), stdout=subprocess.PIPE, universal_newlines=True)
    check(done.stdout.split() == ['lammps.cmap'], 'the job takes the maps from the deck and looks for no other file', done.stdout)
    code, log, out = run(lmp, top / 'maps', text)
    check((top / 'maps/files/lammps.cmap').read_text() == (top / 'maps/lammps.cmap').read_text(), 'the same file')
    rows = thermo(log)[-6:]
    drift = KCAL * (rows[-1]['TotEng'] - rows[0]['TotEng']) if code == 0 else 1e9
    check(rows[-1].get('Step') == 600 and abs(drift) < 15, 'the CHARMM peptide keeps its energy, 0.5 ps NVE', (drift, out[-500:]))
    text, err = make(top / 'maps-on', MD, peptide, Ensemble='NVE', Temperature=300, TimeStep=2, Steps=10, ThermoEvery=10, ContinueFrom='x')
    shutil.copy(str(top / 'maps/lammps.restart.end'), str(top / 'maps-on/lammps.continue'))
    code, log, out = run(lmp, top / 'maps-on', text)
    again = thermo(log)
    check(code == 0 and abs(again[0]['PotEng'] - rows[-1]['PotEng']) < 0.05, 'a restart with torsion maps goes on where it ended',
          (again[:1], rows[-1], out[-500:], log[-500:]))
    print('CHARMM peptide: drift %.2f kJ/mol in 0.5 ps' % drift)


def cutoffs(top, lmp):
    """The .mdp of the folder: taken over, or named where it differs."""
    theirs, below = {'PreparedCutoffs': 'as in the GROMACS run (.mdp)'}, {'PreparedCutoffs': 'those given below'}
    odd = 'not as in GROMACS'

    def ask(name, where, **settings):
        text, err = make(top / name, MD, where, Ensemble='NVE', Steps=1, ThermoEvery=1, **settings)
        check(text is not None, 'a deck: ' + name, err)
        found = []
        lammps_check.check((text or '').splitlines(), 0, lambda mark, line, what, said: found.append((mark, what, said)))
        return text or '', [said for mark, what, said in found if (mark, what) == ('UNSURE', 'cutoffs')]
    peptide = system(top, 'peptide', '\n')
    text, said = ask('mdp-none', peptide, **theirs)
    check('has no .mdp file' in text and odd not in text and 'tail yes' in text, 'without a .mdp the values given are used, and the deck says so')
    (peptide / 'run.mdp').write_text('coulombtype = PME\nrcoulomb = 0.9\nrvdw = 0.9\nvdw-modifier = Force-switch\nrvdw_switch = 0.7\nconstraints = all-bonds\n')
    text, said = ask('mdp-switch', peptide, KspaceAccuracy=1e-8, Constraints='none', **theirs)
    check('lj/gromacs 7 9' in text and 'tail yes' not in text and not said, 'cutoff, switch and no correction from the .mdp', said)
    if lmp:
        code, log, out = run(lmp, top / 'mdp-switch', text)
        want = sum(json.loads((FIXTURES / 'references.json').read_text())['peptide, force switch'].values())
        potential = KCAL * thermo(log)[0]['PotEng'] if code == 0 else 0
        print('with the .mdp: LAMMPS %.3f, GROMACS %.3f kJ/mol' % (potential, want))
        check(abs(potential - want) < 0.2, "the energy of GROMACS with the folder's force switch", (potential, want, out[-500:]))
    for name, more in (('mdp-below', below), ('mdp-old', {})):
        text, said = ask(name, peptide, **more)
        check('lj/cut/coul/long 10' in text and len(said) == 1 and 'to 9 A with a force switch from 7 A, without correction' in said[0],
              'the values given are used, and the checker names the difference: ' + name, said)
    (peptide / 'run.mdp').write_text('coulombtype = PME\nrvdw = 1.0\nDispCorr = EnerPres\n')
    text, said = ask('mdp-same', peptide, **below)
    check(not said, 'nothing is said where both are the same', said)
    (peptide / 'run.mdp').write_text('coulombtype = Reaction-Field\nepsilon-rf = 78\nrvdw = 1.2\n')
    text, said = ask('mdp-field', peptide, **theirs)
    check('lj/cut/coul/long 12' in text and any('coulombtype = reaction-field' in s for s in said), 'electrostatics that are not converted are named', said)
    (peptide / 'old.mdp').write_text('coulombtype = PME\nrvdw = 0.8\n')
    os.utime(str(peptide / 'old.mdp'), (1, 1))
    text, said = ask('mdp-two', peptide, **theirs)
    check('lj/cut/coul/long 12' in text and any('old.mdp' in s for s in said), 'the newest of two .mdp files, the other is named', said)


def continued(top, lmp):
    """Cutoffs and correction changed in a continued run count: its first energy and
    pressure are those of a new run on the last coordinates of the first."""
    md = dict(Ensemble='NVE', TimeStep=2, Steps=10, ThermoEvery=10, Cutoff=9)
    switch = 'coulombtype = PME\nrcoulomb = 0.9\nrvdw = 0.9\nvdw-modifier = Force-switch\nrvdw_switch = 0.7\n'
    theirs = {'PreparedCutoffs': 'as in the GROMACS run (.mdp)'}
    for name, first, others in (('water', {}, ({}, {'Cutoff': 7}, {'TailCorrection': 0})), ('peptide', {}, (theirs,)), ('peptide', theirs, ({},))):
        where = top / ('from-%s-%d' % (name, len(first)))
        where.mkdir()
        system(where, name).rename(where / 'run')
        where /= 'run'
        (where / 'run.mdp').write_text(switch)
        base = top / (where.parent.name + '-a')
        text, err = make(base, MD, where, WriteRestart=1, **dict(md, **first))
        (base / 'lammps.lmpin').write_text(text.replace('\nquit\n', '\nwrite_dump all custom end.dump id type x y z ix iy iz modify format float %.15g\nquit\n', 1))
        code, log, out = run(lmp, base, text)
        check(code == 0, 'the first run', out[-500:])
        for i, other in enumerate(others):
            rows = []
            for kind in ('on', 'new'):
                folder = top / ('%s-%s-%d' % (where.parent.name, kind, i))
                text, err = make(folder, MD, where, **dict(md, **dict(other, **({'ContinueFrom': 'x'} if kind == 'on' else {}))))
                shutil.copy(str(base / ('lammps.restart.end' if kind == 'on' else 'end.dump')), str(folder / ('lammps.continue' if kind == 'on' else 'end.dump')))
                if kind == 'new':
                    (folder / 'lammps.lmpin').write_text(text.replace('\nthermo 10\n', '\nread_dump end.dump 10 x y z ix iy iz box yes\nthermo 10\n', 1))
                else:
                    check('# here: ' in text, 'a continued run keeps the notes on its cutoffs')
                code, log, out = run(lmp, folder, text)
                rows += thermo(log)[:1] or [{'PotEng': 0, 'failed': out[-500:]}]
            on, new = rows
            print('%s, then %s: %s, new %s' % (where.parent.name, other, on['PotEng'], new['PotEng']))
            check(new['PotEng'] and abs(on['PotEng'] - new['PotEng']) < 0.02, 'the energy with the settings of the continued run', rows)


METHANE = '''[ defaults ]
1 2 yes 0.5 0.8333
[ atomtypes ]
c3 6 12.01 0 A 0.34 0.45
hc 1 1.008 0 A 0.26 0.07
[ moleculetype ]
CH4 3
[ atoms ]
1 c3 1 CH4 C 1 0
%s[ bonds ]
%s[ system ]
methane
[ molecules ]
CH4 1
''' % (''.join('%d hc 1 CH4 H%d 1 0\n' % (i, i) for i in range(2, 6)), ''.join('1 %d 1 0.109 280000\n' % i for i in range(2, 6)))


def methane(top):
    folder = top / 'methane'
    folder.mkdir()
    (folder / 'topol.top').write_text(METHANE)
    ends = ((0, 0, 0), (1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1))
    (folder / 'confout.gro').write_text('methane\n5\n' + ''.join('    1CH4  %5s%5d%8.3f%8.3f%8.3f\n' % (
        'C' if i == 1 else 'H%d' % i, i, *(1 + 0.063 * u for u in x)) for i, x in enumerate(ends, 1)) + '   3.0 3.0 3.0\n')
    text, err = make(top / 'methane-2', MD, folder, Ensemble='NVE', TimeStep=2, Steps=10, Cutoff=9)
    check(text is None and 'CH4, atoms 1-2-3-4-5: LAMMPS holds at most three' in err, 'refused: methane at 2 fs', err)
    text, err = make(top / 'methane-1', MD, folder, Ensemble='NVE', TimeStep=1, Steps=10, Cutoff=9)
    check(text and 'fix constraints' not in text and '# bonds with hydrogen left flexible' in text, 'methane at 1 fs, flexible', err)


def foursite(top, lmp):
    """TIP4P: three atoms per water everywhere; a restart; the density."""
    water = system(top, 'tip4p')
    text, err = make(top / 'four', MD, water, Ensemble='NPT', Temperature=300, Pressure=1, TimeStep=2, Steps=1500, ThermoEvery=50,
                     Cutoff=9, StageMinimise=1, MaxSteps=100, StageEquilibrate=1, EquilibrationSteps=500, WriteRestart=1)
    check(text and 'pair_style lj/cut/tip4p/long 2 1 1 1 0.15' in text and 'kspace_style pppm/tip4p' in text and '\n648 atoms' in text,
          'a deck with four-site water', err)
    if not lmp:
        return
    code, log, out = run(lmp, top / 'four', text)
    rows = thermo(log)[-20:]
    density = sum(r.get('Density', 0) for r in rows) / len(rows)
    print('TIP4P density %.3f g/cm3' % density)
    check(code == 0 and 0.94 < density < 1.06, 'the density of TIP4P water at 1 bar', (density, out[-500:]))
    text, err = make(top / 'four-on', MD, water, Ensemble='NVE', TimeStep=2, Steps=500, ThermoEvery=50, Cutoff=9, ContinueFrom='x')
    shutil.copy(str(top / 'four/lammps.restart.end'), str(top / 'four-on/lammps.continue'))
    code, log, out = run(lmp, top / 'four-on', text)
    again = thermo(log)
    check(code == 0 and abs(again[0]['PotEng'] - rows[-1]['PotEng']) < 0.05, 'a restart of four-site water goes on where it ended',
          (again[:1], rows[-1], out[-500:]))
    drift = KCAL * (again[-1]['TotEng'] - again[0]['TotEng'])
    check(abs(drift) < 15, 'four-site water keeps its energy, 1 ps NVE', drift)


def main():
    lmp = shutil.which('lmp')
    top = Path(tempfile.mkdtemp(prefix='ecce-lammps-prepared-'))
    top = top.resolve()
    try:
        refusals(top)
        if lmp:
            continued(top, lmp)
        cutoffs(top, lmp)
        methane(top)
        foursite(top, lmp)
        if any((d / 'amber99sb-ildn.ff').is_dir() for d in md_forcefield.library()):
            cage = top / 'cage'
            cage.mkdir()
            for name in ('ecceSession.gmxtop', 'ecceSession_ecceMdPrepare.gro', 'posre.itp', 'view.gro'):
                shutil.copy(str(CAGE / name), str(cage))
            ff, _, gro = md_forcefield.prepared(cage)
            whole = md_forcefield.read_gromacs(FIXTURES / 'trpcage.top')
            check(gro.name == 'ecceSession_ecceMdPrepare.gro', 'the structure of the Prepare, not the one for the Viewer', gro)
            mine, theirs = (next(m for n, m in f.molecules.items() if n.startswith('Protein')) for f in (ff, whole))
            check(vars(mine) == vars(theirs), 'includes read here give the force field of grompp -pp')
            text, err = make(top / 'cage-deck', MD, cage)
            check(text and 'fix constraints all shake' in text, 'a deck of Trp-cage in water', err)
        else:
            print('note  no GROMACS force fields here: Trp-cage not read')
        if not lmp:
            print('note  lmp is not installed: no runs')
            return check.finish() or 77
        water, stored = top / 'gmx-water', json.loads((FIXTURES / 'references.json').read_text())['water']
        common = dict(TailCorrection=0, KspaceAccuracy=1e-8, Cutoff=9)
        text, err = make(top / 'zero', MD, water, Ensemble='NVE', Steps=1, ThermoEvery=1, **common)
        code, log, out = run(lmp, top / 'zero', text)
        potential = KCAL * thermo(log)[0]['PotEng'] if code == 0 else 0
        said = 'step 0: LAMMPS %.3f, GROMACS %.3f kJ/mol' % (potential, sum(stored.values()))
        print(said)
        check(abs(potential - sum(stored.values())) < 0.1, 'the energy of GROMACS', said + out[-500:])
        text, err = make(top / 'nvt', MD, water, Ensemble='NVT', Temperature=300, TimeStep=2, Steps=1000,
                         StageMinimise=1, MaxSteps=100, WriteRestart=1)
        code, log, out = run(lmp, top / 'nvt', text)
        rows = thermo(log)
        check(code == 0 and rows[-1]['Step'] == 1000, '1000 steps NVT', out[-600:] + log[-600:])
        mean = sum(r['Temp'] for r in rows[-6:]) / 6
        check(abs(mean - 300) < 30, 'about 300 K', mean)
        (top / 'x.param').write_text('inputFile: lammps.lmpin\n')
        shutil.copy(str(top / 'x.param'), str(top / 'nvt'))
        subprocess.run([sys.executable, str(PARSERS / 'lammps.launchpp'), '-p', 'x.param'], cwd=str(top / 'nvt'), check=True)
        made = (top / 'nvt/ecce-structure.mvm').read_text()
        check('num_atoms: 648\n' in made and made.count('\nO ') == 216 and 'num_bonds: 432\n' in made, 'the structure of the calculation')
        text, err = make(top / 'on', MD, water, Ensemble='NVT', Temperature=300, TimeStep=2, Steps=10, ThermoEvery=10,
                         ContinueFrom='x')
        shutil.copy(str(top / 'nvt/lammps.restart.end'), str(top / 'on/lammps.continue'))
        code, log, out = run(lmp, top / 'on', text)
        again = thermo(log)
        check(code == 0 and abs(again[0]['PotEng'] - rows[-1]['PotEng']) < 0.05, 'a restart goes on where it ended',
              (again[:1], rows[-1], out[-500:], log[-500:]))
        # Dihedrals, constrained X-H bonds and rigid water together, in a tilted cell.
        text, err = make(top / 'nve', MD, system(top, 'trpcage'), Ensemble='NVE', Temperature=300, TimeStep=2, Steps=600,
                         ThermoEvery=50, StageMinimise=1, MaxSteps=100, StageEquilibrate=1, EquilibrationSteps=300)
        code, log, out = run(lmp, top / 'nve', text)
        rows = thermo(log)[-11:]
        drift = KCAL * (rows[-1]['TotEng'] - rows[0]['TotEng']) if code == 0 else 1e9
        check(rows[-1]['Step'] == 900 and abs(drift) < 15, 'Trp-cage in water keeps its energy, 1 ps NVE', (drift, out[-500:]))
        charmm(top, lmp)
        # Under fix shake this minimisation blew up within 100 steps.
        text, err = make(top / 'geometry', 'Geometry', top / 'gmx-trpcage', MaxSteps=200)
        code, log, out = run(lmp, top / 'geometry', text)
        ends = [r['PotEng'] for r in thermo(log)] if code == 0 else [0, 0]
        check(ends[-1] < ends[0] - 100, 'a minimisation with rigid water goes downhill', (ends[0], ends[-1], out[-500:]))
        text, err = make(top / 'npt', MD, water, Ensemble='NPT', Temperature=300, Pressure=1, TimeStep=2, Steps=1500,
                         ThermoEvery=50, Cutoff=9, StageMinimise=1, MaxSteps=100, StageEquilibrate=1, EquilibrationSteps=300)
        code, log, out = run(lmp, top / 'npt', text)
        rows = thermo(log)[-20:]
        density = sum(r.get('Density', 0) for r in rows) / len(rows)
        check(code == 0 and 0.94 < density < 1.06, 'the density of water at 1 bar', (density, out[-500:]))
        print('drift %.2f kJ/mol in 1 ps, density %.3f g/cm3' % (drift, density))
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
