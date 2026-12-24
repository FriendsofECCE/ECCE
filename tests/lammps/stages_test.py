#!/usr/bin/env python3
"""Several stages in one LAMMPS run (#1483): what the deck says, and a real run
through gensub's job script and lammps.desc.

    tests/lammps/stages_test.py        (without lmp the decks only)
"""
import re
import shutil
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
PARSERS = HERE.parents[1] / 'scripts/parsers'
sys.path.insert(1, str(PARSERS))
import md_stretch                                                 # noqa: E402
import results_test                                               # noqa: E402
from metals_test import crystal                                   # noqa: E402
from systems import ARGON, deck, fcc                              # noqa: E402

check = results_test.check
MD = 'Molecular Dynamics'
CRYSTAL = fcc(['Ar'], 5.4, 3)
BASE = dict(LJParameters=ARGON, Cutoff=8, Temperature=60, TimeStep=2, Steps=400, ThermoEvery=50, FrameEvery=50)
ALL = dict(BASE, StageMinimise=1, StageHeating=1, HeatingSteps=300, StageEquilibrate=1, EquilibrationSteps=200,
           EquilibrationEnsemble='NPT', TemperatureRamp=1, FinalTemperature=80)
REAL = (4.184, 1e-3, 1.01325)


def commands(folder, structure=CRYSTAL, **settings):
    folder = Path(tempfile.mkdtemp(dir=str(folder))) / 'deck'
    text, err = deck(folder, structure[0], structure[1], MD, **settings)
    return (text or '').split('\nquit\n')[0], err


def decks(top):
    plain, _ = commands(top, **BASE)
    off, _ = commands(top, **dict(BASE, StageMinimise=0, StageHeating=0, StageEquilibrate=0, HeatingSteps=7, FinalTemperature=5))
    check(plain and plain == off, 'stages switched off leave the deck as it was')
    text, err = commands(top, **ALL)
    order = re.findall(r'(?m)^(?:# ecce-stage|minimize|dump trajectory|velocity|run) ?.*', text)
    check([w.split()[0] if w[0] != '#' else w[13:] for w in order] ==
          ['minimisation', 'minimize', 'dump', 'velocity', 'heating before step 500', 'run',
           'equilibration before step 500', 'run', 'production from step 500', 'run'],
          'the order of the stages', err or order)
    check(re.findall(r'(?m)^run (.*)', text) == ['300 upto', '500 upto', '900 upto'], 'the steps add up')
    check(re.findall(r'(?m)^fix integrate all (\S+ temp \S+ \S+)', text) == ['nvt temp 10 60', 'npt temp 60 60', 'nvt temp 60 80'],
          'ensemble and temperatures of each stage', text)
    text, _ = commands(top, **dict(ALL, Ensemble='NVE'))
    check('fix integrate all nve\nrun 900 upto' in text, 'NVE production takes no ramp', text)
    for what, structure, change, words in (
            ('NPT equilibration without a cell', (CRYSTAL[0], None), {}, 'needs a periodic cell'),
            ('heating from nothing', CRYSTAL, dict(HeatingFrom=0), 'the heating starts from'),
            ('an ensemble equilibration has not', CRYSTAL, dict(EquilibrationEnsemble='NVE'), 'not offered'),
            ('heating to 0 K', CRYSTAL, dict(Ensemble='NVE', Temperature=0), 'above 0 K')):
        text, err = commands(top, structure, **dict(ALL, **change))
        check(not text and words in err, 'refused: ' + what, err or text)


OWN = ('region low block INF INF INF INF INF 3; group low region low;fix hold low setforce 0 0 0; velocity low set 0 0 0;'
       'print "one; two"')


def own_lines(top):
    """The user's own commands (part 3): one marked place, and they act."""
    first = '# ecce-own-lines begin\nregion low block INF INF INF INF INF 3\ngroup low region low\n'
    last = 'velocity low set 0 0 0\nprint "one; two"\n# ecce-own-lines end\n'
    for what, settings, before, after in (
            ('one stage', BASE, 'dist gaussian\n', 'fix integrate'), ('several stages', ALL, 'dist gaussian\n', '# ecce-stage heating')):
        plain, _ = commands(top, **settings)
        text, err = commands(top, **dict(settings, OwnLines=OWN))
        check(text and before + first in text and last + after in text and
              re.sub(r'(?s)# ecce-own-lines begin.*own-lines end\n', '', text) == plain,
              'own lines after the velocities, the rest unchanged: ' + what, err or text)
        check(commands(top, **dict(settings, OwnLines=' ; '))[0] == plain, 'nothing but ";" writes nothing: ' + what)
    folder = Path(tempfile.mkdtemp(dir=str(top))) / 'deck'
    text, err = deck(folder, CRYSTAL[0], CRYSTAL[1], 'Geometry', LJParameters=ARGON, Cutoff=8, OwnLines=OWN)
    check(text and last + 'min_style cg\nminimize' in text, 'own lines before the minimisation', err or text)
    for line, words in (('run 10', 'would change'), ('fix a all nve; timestep 2', 'would change'), ('fix integrate all nve', 'would change'),
                        ('# ecce-stage production from step 0', 'comment'), ('fix a all &', 'ends in &'), ('print "a', 'not closed')):
        text, err = commands(top, **dict(BASE, OwnLines=line))
        check(not text and words in err, 'refused: ' + line, err or text)
    if not shutil.which('lmp'):
        return
    results_test.RUNS['own'] = (CRYSTAL, MD, dict(ALL, OwnLines=OWN, StageMinimise=0, EquilibrationEnsemble='NVT', Ensemble='NVE'), REAL)
    if results_test.job(top / 'own', 'own'):
        trace = results_test.properties(top / 'own', MD)['GEOMTRACE']
        start, end = trace[0][1], trace[-1][1]
        moved = [max(abs(a - b) for a, b in zip(start[i:i + 3], end[i:i + 3])) for i in range(0, len(start), 3)]
        low = [m for m, z in zip(moved, start[2::3]) if z < 3]
        high = [m for m, z in zip(moved, start[2::3]) if z >= 3]
        check(low and max(low) < 1e-6 and min(high) > 1e-3, 'the held layer stays through all stages, the rest moves', (max(low), min(high)))


def stretching(top):
    """Stretching (last part): the input, the refusals, the curve's slope and a run of copper."""
    plain, _ = commands(top, **BASE)
    check(commands(top, **dict(BASE, StretchAxis='y', StretchStrain=9))[0] == plain, 'no stretching unless it is asked for')
    text, err = commands(top, **dict(BASE, Ensemble='NVT', Stretch=1, StretchAxis='y', StretchBy='rate', StretchRate=0.002))
    check(text and 'fix stretch all deform 1 y erate 2e-06 units box' in text and re.search(r'fix integrate all npt temp .* x 0 0 1000 z 0 0 1000\n', text),
          'a rate per ps in the time unit of the deck, the other two directions at zero pressure', err or text)
    text, err = commands(top, **dict(ALL, Ensemble='NVE', Stretch=1, StretchSides='fixed'))
    check(text and text.count('fix stretch') == 1 and text.index('production from') < text.index('fix stretch') and
          'fix integrate all nve\nvariable' in text, 'only production is stretched, sides held', err or text)
    for more, words in (({'Ensemble': 'NPT'}, 'barostat'), ({'StretchStrain': 0}, 'other than 0'), ({'StretchStrain': -60}, 'half its length'),
                        ({'StretchAxis': 'w'}, 'not offered')):
        text, err = commands(top, **dict(BASE, Stretch=1, **{**{'Ensemble': 'NVT'}, **more}))
        check(not text and words in err, 'refused: %s' % more, err or text)
    text, err = deck(Path(tempfile.mkdtemp(dir=str(top))) / 'deck', CRYSTAL[0], None, MD, LJParameters=ARGON, Stretch=1)
    check(not text and 'periodic cell' in err, 'refused without a cell', err or text)
    line = [(0.001 * i, 0.5 + 70 * 0.001 * i + (5 if i > 10 else 0)) for i in range(30)]
    check(abs(md_stretch.slope(line) - 70) < 1e-9 and md_stretch.slope(line[:4]) is None, 'the slope up to 1 %, none from 4 points')
    if not shutil.which('lmp') or not Path('/usr/share/lammps/potentials/Cu_mishin1.eam.alloy').exists():
        return
    results_test.RUNS['stretch'] = (crystal(['Cu'], 'fcc', 3.615, 4), MD, dict(
        theory='EAM', Potential='Cu_mishin1.eam.alloy', Temperature=10, TimeStep=2, Steps=15000, ThermoEvery=100,
        FrameEvery=5000, Stretch=1), (96.48533212, 1.0, 1.0))
    if results_test.job(top / 'stretch', 'stretch'):
        done = results_test.subprocess.run([sys.executable, str(PARSERS / 'lammps.stretch')], stdin=open(str(top / 'stretch/lammps.stretch')),
                                           stdout=results_test.subprocess.PIPE, universal_newlines=True).stdout
        modulus = float(re.search(r'key: MDYOUNG\nsize:\n1\nvalues:\n(\S+)', done).group(1))
        # C11 = 169.9, C12 = 122.6 GPa for this potential: 67.1 at zero strain.
        check(abs(modulus - 67.1) < 5, "Young's modulus of copper along <100>", modulus)


def ramps(top):
    """Temperature and pressure that change and are then held, and shear."""
    argon = dict(BASE, Ensemble='NPT', Temperature=40, TemperatureRamp=1, FinalTemperature=20, PressureRamp=1, Pressure=1, FinalPressure=500,
                 PressDamp=500, TimeStep=2, Steps=3000, ThermoEvery=50)
    text, err = commands(top, **argon)
    check(text and 'npt temp 40 20 100 iso 0.9869232667 493.4616334 500\nrun 3000' in text, 'both change over the run, in atm', err or text)
    text, err = commands(top, **dict(argon, HoldSteps=3000))
    check(text and '# ecce-stage ramp before step 3000\n' in text and 'npt temp 20 20 100 iso 493.4616334 493.4616334 500\nrun 6000 upto' in text,
          'then held at the end values', err or text)
    text, err = commands(top, **dict(argon, HoldSteps=100, ContinueFrom='/x'))
    check(not text and 'not both' in err, 'no hold in a continued run', err or text)
    text, err = commands(top, **dict(argon, FinalPressure='high'))
    check(not text and 'must be a number' in err, 'a pressure is a number', err or text)
    text, err = commands(top, **dict(BASE, Ensemble='NVT', TemperatureRamp=0, PressureRamp=1, HoldSteps=100))
    check(text and 'ramp' not in text and 'run 100' not in text, 'no hold without a change', err or text)
    shear = dict(BASE, Ensemble='NVT', Stretch=1, StretchAxis='xy')
    text, err = commands(top, **shear)
    check(text and re.search(r'fix stretch all deform 1 xy erate \S+ units box flip no\n', text) and 0 < text.find('change_box all triclinic\n') < text.index('dump trajectory')
          and 'z 0 0 1000 scalexy no scalexz no scaleyz no\n' in text, 'shear, with the three lengths free', err or text)
    text, err = commands(top, **dict(shear, StretchStrain=60))
    check(not text and '50 %' in err, 'too much shear is refused', err or text)
    if not shutil.which('lmp'):
        return
    results_test.RUNS['ramp'] = (CRYSTAL, MD, dict(argon, HoldSteps=3000), REAL)
    if results_test.job(top / 'ramp', 'ramp'):
        found = results_test.properties(top / 'ramp', MD)
        heat, press = ([v[0] for _, v, _ in found[k]] for k in ('TEMPVEC', 'PRESSVEC'))
        mean = lambda x: sum(x) / len(x)
        check(mean(heat[5:20]) > 28 and abs(mean(heat[80:]) - 20) < 2, 'cooled from 40 to 20 K, then held', (mean(heat[5:20]), mean(heat[80:])))
        check(mean(press[80:]) > mean(press[5:20]) + 250, 'the pressure went up', (mean(press[5:20]), mean(press[80:])))
        check(found['MDPRODSTART'][-1][1][0] == 6.0, 'the averages are those of the hold', found['MDPRODSTART'])
    if not Path('/usr/share/lammps/potentials/Cu_mishin1.eam.alloy').exists():
        return
    for sides in ('fixed', 'free'):
        results_test.RUNS['shear'] = (crystal(['Cu'], 'fcc', 3.615, 4), MD, dict(
            theory='EAM', Potential='Cu_mishin1.eam.alloy', Temperature=10, TimeStep=2, Steps=15000, ThermoEvery=100,
            FrameEvery=5000, Stretch=1, StretchAxis='xy', StretchSides=sides), (96.48533212, 1.0, 1.0))
        if results_test.job(top / ('shear-' + sides), 'shear'):
            done = results_test.subprocess.run([sys.executable, str(PARSERS / 'lammps.stretch')], stdin=open(str(top / ('shear-' + sides) / 'lammps.stretch')),
                                               stdout=results_test.subprocess.PIPE, universal_newlines=True).stdout
            found = re.search(r'key: MDSHEAR\nsize:\n1\nvalues:\n(\S+)', done)
            # C44 of this potential is 76.2 GPa.
            check(found and abs(float(found.group(1)) - 76.2) < 5, 'the shear modulus of copper, sides ' + sides, done[-300:])
            last = float(re.search(r'rowlabels:\n(.*)', done).group(1).split()[-1])
            check(abs(last - 3) < 0.05, 'the shear reaches 3 %', last)


def real(top):
    results_test.RUNS['stages'] = (CRYSTAL, MD, dict(ALL, MaxSteps=1, ForceTolerance=0, EnergyTolerance=0), REAL)
    folder = top / 'stages'
    if not results_test.job(folder, 'stages'):
        return
    log = (folder / 'lammps.lmpout').read_text()
    check('Stopping criterion = max iterations' in log, 'the minimisation ran out of steps, and the run is still complete', log)
    found = results_test.properties(folder, MD)
    times = [v[0] for _, v, _ in found['TIMEVEC']]
    check(times[0] == 0 and abs(times[-1] - 1.8) < 1e-9 and times == sorted(times), 'one clock from the heating on', times)
    check(min(v[0] for _, v, _ in found['TEMPVEC']) > 0, 'no 0 K rows from the minimisation')
    start = found['MDPRODSTART']
    check(all(abs(v[0] - 1.0) < 1e-9 and unit == 'ps' for _, v, unit in start) and len(start) == 3,
          'production starts at 1 ps, and each stage says so', start)
    # The Progress box: the 9 rows of steps 500 to 900, by the real monitor.
    production = [v[0] for (_, v, _), t in zip(found['TEMPVEC'], times) if t >= 1.0][1:]
    results_test.progress(folder, ['gmx-temp step=900'],
                          r'gmx-temp step=900 .*avg=%.6g sd=\S+ n=9\b' % (sum(production) / len(production)))
    frames = [v[0] for _, v, _ in found['FRAMETIME']]
    check(len(frames) == 19 and frames == [round(0.1 * i, 10) for i in range(19)], 'the frames have the same clock', frames)
    loops = [float(x) for x in re.findall(r'Loop time of (\S+)', log)]
    check(len(loops) == 4 and abs(found['ETIME'][-1][1][0] - sum(loops)) < 1e-6, 'the elapsed time is that of all stages')

    # The job hands the analysis program production only.
    script = (folder / 'submit__lammps').read_text()
    cut = script[script.index('  first=$('):script.index('  if [ -z "$mda" ] ||')]
    done = results_test.subprocess.run(['sh', '-c', 'traj=lammps.lammpstrj\n' + cut + 'grep -A1 "ITEM: TIMESTEP" $traj'],
                                       cwd=str(folder), stdout=results_test.subprocess.PIPE, universal_newlines=True)
    steps = [int(x) for x in re.findall(r'(?m)^(\d+)$', done.stdout)]
    check(steps == list(range(500, 901, 50)), 'the analysis gets the production frames', steps)


def restart(top):
    """200 + 200 steps give the energy of 400 at once, in new folders."""
    clay = results_test.KAOLINITE
    base = dict(theory='ClayFF', Ensemble='NVT', Temperature=300, TimeStep=0.5, Steps=200, ThermoEvery=50, FrameEvery=50)
    for name, structure, settings in (('argon', CRYSTAL, dict(BASE, Steps=200)), ('clay', clay, base)):
        last, times = {}, []
        for part, change in (('whole', dict(Steps=400)), ('first', dict(WriteRestart=1, RestartEvery=80)),
                             ('second', dict(ContinueFrom=str(top / (name + '-first')), StageHeating=1))):
            results_test.RUNS[part] = (structure, MD, dict(settings, **change), REAL)
            folder = top / (name + '-' + part)
            if not results_test.job(folder, part):
                return
            found = results_test.properties(folder, MD)
            last[part] = found['TEVEC'][-1][1][0]
            times = [v[0] for _, v, _ in found['FRAMETIME']], [v[0] for _, v, _ in found['TIMEVEC']]
        check(abs(last['second'] - last['whole']) < 1e-4 * abs(last['whole']), name + ': two halves equal the whole', last)
        check(times[0] == times[1] and abs(times[0][-1] - 0.4 * settings['TimeStep']) < 1e-9, name + ': the clock goes on', times)
    files = sorted(p.name for p in (top / 'argon-first').glob('lammps.restart.*'))
    check(files == ['lammps.restart.1', 'lammps.restart.2', 'lammps.restart.end'], 'the restart files', files)


def main():
    top = Path(tempfile.mkdtemp(prefix='lammps-stages-'))
    try:
        decks(top)
        own_lines(top)
        stretching(top)
        ramps(top)
        if shutil.which('lmp'):
            real(top)
            restart(top)
        else:
            print('note  lmp is not installed: the decks only')
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
