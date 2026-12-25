#!/usr/bin/env python3
"""Position restraints of the LAMMPS decks (#1482): which atoms, the strength
and its unit, the release, the refusals; with lmp a protein in water."""
import math
import re
import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from prepared_test import MD, check, make, system    # noqa: E402
from stages_test import BASE, CRYSTAL, commands    # noqa: E402
from systems import deck, run, thermo    # noqa: E402

STAGES = dict(Ensemble='NVT', Temperature=300, TimeStep=1, StageMinimise=1, MaxSteps=100, StageHeating=1, HeatingSteps=400,
              StageEquilibrate=1, EquilibrationSteps=1600, Steps=400, ThermoEvery=100, FrameEvery=200, Restrain=1)


def decks(top):
    argon = dict(BASE, Ensemble='NVT', StageEquilibrate=1, EquilibrationSteps=400, Restrain=1, RestrainAtoms='atoms by number',
                 RestrainNumbers='1-3, 7')
    text, err = commands(top, **argon)
    # 1000 kJ/mol/nm2 = 2.390 kcal/mol/A2, with half the constant times the square in both programs.
    check(text and 'group ecce_tied id 1:3 7\nfix ecce_spring1 ecce_tied spring/self 2.390057361\n' in text, 'atoms and unit', err or text)
    check(text and text.index('run 400 upto') < text.index('unfix ecce_spring1') < text.index('production from'), 'gone before production', text)
    text, _ = commands(top, **dict(argon, RestrainRelease='in four steps'))
    check(text and re.findall(r'(?m)^(?:run|unfix ecce_s).*', text)[:7] == [
        'run 100 upto', 'unfix ecce_spring1', 'run 200 upto', 'unfix ecce_spring2', 'run 300 upto', 'unfix ecce_spring3', 'run 400 upto']
          and text.count('spring/self 0.5975143403') == 4, 'a quarter goes after each quarter', text)
    text, _ = commands(top, **dict(argon, RestrainRelease='never', StageEquilibrate=0))
    check(text and 'unfix' not in text and 'fix ecce_spring_' in text, 'kept to the end', text)
    text, err = commands(top, **dict(argon, ContinueFrom='/x'))
    check(text and 'spring' not in text, 'a continued run is past them', err or text)
    for more, words in ((dict(RestrainNumbers='1-9999'), 'numbers from 1 to'), (dict(RestrainNumbers=''), 'no atoms are left'),
                        (dict(StageEquilibrate=0), 'before the run starts'), (dict(StageEquilibrate=0, StageHeating=1, RestrainRelease='in four steps'), 'switch on Equilibrate'),
                        (dict(RestrainAtoms='all heavy atoms but water and ions'), 'by number'), (dict(Stretch=1), 'one of the two')):
        text, err = commands(top, **dict(argon, **more))
        check(not text and words in err, 'refused: %s' % more, err or text)


def continued(top):
    """Springs that stay: a continued run ties the atoms to where the first run
    did, and atoms that were free before to where it starts itself."""
    lmp = shutil.which('lmp')
    if not lmp:
        return
    argon = dict(BASE, Ensemble='NVT', Temperature=80, TimeStep=2, Steps=2000, ThermoEvery=100, WriteRestart=1, Restrain=1,
                 RestrainAtoms='atoms by number', RestrainNumbers='1-20', RestrainRelease='never', RestrainForce=20)

    def energies(name, **more):
        text, err = deck(top / name, CRYSTAL[0], CRYSTAL[1], MD, **dict(argon, **more))
        if 'ContinueFrom' in more:
            shutil.copy(str(top / 'tied/lammps.restart.end'), str(top / name / 'lammps.continue'))
        code, log, out = run(lmp, top / name, text or '')
        check(code == 0, 'the run ' + name, err + out[-500:])
        return [r['PotEng'] for r in thermo(log)] or [0]
    end = energies('tied')[-1]
    same = energies('same', ContinueFrom='x', Steps=100)[0]
    check(abs(same - end) < 1e-3, 'the springs of a continued run have the places of the first run', (end, same))
    # At their places the springs have no energy, so the potential energy falls.
    more = energies('more', ContinueFrom='x', Steps=100, RestrainNumbers='1-25')[0]
    check(end - 20 < more < end - 0.02, 'other atoms are tied to where the continued run starts', (end, more))


def protein(top):
    text, err = make(top / 'cage', MD, system(top, 'trpcage'), RestrainRelease='in four steps', **STAGES)
    ids = [int(x) for part in re.findall(r'(?m)^group ecce_tied id (.*)', text or '') for w in part.split()
           for x in range(int(w.split(':')[0]), int(w.split(':')[-1]) + 1)]
    names = [line[10:15].strip() for line in (top / 'gmx-trpcage/confout.gro').read_text().split('\n')[2:]]
    check(ids and max(ids) <= 304 and all(names[i - 1][0] != 'H' for i in ids) and len(ids) == 154, 'the 154 heavy atoms of the peptide',
          err or len(ids))
    check(text and text.rindex('spring/self', 0, text.index('minimize')) < text.rindex('fix constraints', 0, text.index('unfix constraints\nmin'))
          if text else False, 'SHAKE stays the last force', err)
    if not shutil.which('lmp') or not text:
        return
    code, log, out = run('lmp', top / 'cage', text)
    if not check(code == 0 and 'alters forces after fix shake' not in log, 'the run', (log + out)[-1500:]):
        return
    frames = []
    for block in (top / 'cage/lammps.lammpstrj').read_text().split('ITEM: ATOMS')[1:]:
        rows = [line.split() for line in block.split('\n')[1:] if line[:1].isdigit() and len(line.split()) == 9]
        frames.append({int(r[0]): [float(x) for x in r[3:6]] for r in rows})
    tied = set(ids)

    def moved(frame, atoms):
        return math.sqrt(sum(math.dist(frame[i], frames[0][i]) ** 2 for i in atoms) / len(atoms))
    held, water = moved(frames[3], tied), moved(frames[3], [i for i in frames[0] if i > 304])
    # sqrt(3 kT / k) = 0.86 A for independent atoms on these springs.
    check(held < 1.0 < water, 'the peptide is held while the water moves', (held, water))
    print('note  rms displacement (A) of the held atoms per 0.2 ps:', ' '.join('%.2f' % moved(f, tied) for f in frames))


def main():
    top = Path(tempfile.mkdtemp(prefix='lammps-restraints-'))
    try:
        decks(top)
        continued(top)
        protein(top)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
