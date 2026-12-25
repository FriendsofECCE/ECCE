#!/usr/bin/env python3
"""A Martini 3 membrane through GROMACS Prepare without a window (#1204).

martini_source.py builds it, the files are staged as Launch does, the job script of
gensub prepares it, and md.gmxtask writes the input of the later steps with the
"; ECCE-RUN" lines of the topology among the extra .mdp lines.  grompp must take
each step without a warning.  Exit 77 without gmx.

    prepare_test.py                          the test
    prepare_test.py --long DPPC --out DIR    real runs, with the area and thickness
                    [--starts 3] [--ns 30] [--begin 10] [--mdrun '-ntmpi 1 -ntomp 4']
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PARSERS = ROOT / 'scripts' / 'parsers'
PACK = ROOT / 'packs' / 'MARTINI' / 'parsers'
sys.path[:0] = [str(PACK), str(ROOT / 'tests' / 'gromacs_md')]
import martini_membrane as mm         # noqa: E402
import run_tests as rt                # noqa: E402

TASKS = [('optimize', 'ecceMdOptimize'), ('equilibrate', 'ecceMdEquilibrate'), ('dynamics', 'ecceMdDynamics')]
SYSTEMS = {'POPC': 'Lipid1=POPC (one saturated, one unsaturated tail)\nShare1=100\nTemperature=303.15\nSalt=0\n',
           'DPPC': 'Lipid1=DPPC\nShare1=100\nTemperature=323.15\nSalt=0\n',
           'cholesterol': 'Lipid1=POPC\nShare1=70\nLipid2=CHOL\nShare2=30\nLeaflets=each its own\nLowerLipid1=POPE\nLowerShare1=80\n'
                          'LowerLipid2=POPG\nLowerShare2=20\nLipidsPerLeaflet=32\nSalt=0.15\nTemperature=310\n',
           'random': 'Start=random mixture (assembles itself)\nSeed=2\nLipid1=DPPC\nShare1=100\nLipidsPerLeaflet=16\nWaterPerLipid=12\n'
                     'Temperature=323.15\nSalt=0\n'}
#  Area per lipid and Luzzati thickness (nm^2, nm) published for these lipids at these
#  temperatures: K. B. Pedersen et al., ACS Cent. Sci. 2025, doi:10.1021/acscentsci.5c00755, data in
#  github.com/Martini-Force-Field-Initiative/M3-Lipid-Parameters, Martini_lipid_Benchmark/figure1_{apl,db}_data.csv
#  (0.5579 +- 0.0054 and 4.173 +- 0.048; 0.5999 +- 0.0057 and 3.995 +- 0.048).  Measured there with another program
#  on larger membranes, so 4 % is allowed.
PUBLISHED = {'DPPC': (0.5579, 4.173), 'POPC': (0.5999, 3.9954)}
ALLOWED = 0.04
failures = []


def check(good, what, more=''):
    print('%s %s' % ('ok  ' if good else 'FAIL', what), flush=True)
    if not good:
        failures.append(what)
        print(str(more)[-2500:])
    return good


def run(words, **kw):
    return subprocess.run([str(w) for w in words], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **kw)


def run_lines(top, step):
    """The settings one step must have: those of "all", then its own."""
    found = re.findall(r'(?m)^; ECCE-RUN (all|%s) (\S+ = .*)$' % step, Path(top).read_text())
    return [line for which in ('all', step) for name, line in found if name == which]


def prepare(gmx, home, values, folder):
    """Builder, recipe, launch check and job script; the run directory of Prepare."""
    built, rundir = folder / 'built', folder / 'prepare'
    rundir.mkdir(parents=True)
    (folder / 'values').write_text(values)
    r = run([sys.executable, PACK / 'martini_source.py', folder / 'values', built])
    if not check(r.returncode == 0, 'the builder makes the system', r.stdout):
        return None
    for path in built.iterdir():
        new = {'conf.gro': 'conf.gmxmin', 'topol.top': 'topol.gmxmin'}.get(path.name, path.name)
        if path.name != 'summary.txt':
            shutil.copy(path, rundir / new)
    r = subprocess.run([str(PARSERS / 'md.gmxprep')], input='SOURCE=built\n', text=True, stdout=subprocess.PIPE)
    (rundir / 'gromacs.gmxprep').write_text(r.stdout)
    (rundir / 'postParams').write_text('inputFile: gromacs.gmxprep\nrunDir: %s\n' % rundir)
    r = run([PARSERS / 'gromacs.launchpp', '-p', 'postParams'], cwd=rundir,
            env=dict(os.environ, PATH=os.path.dirname(gmx) + os.pathsep + os.environ['PATH']))
    check(r.returncode == 0 and 'accepted' in r.stdout, 'Launch accepts it', r.stdout)
    (rundir / 'subParams').write_text(
        ' -Q Shell\n -H localtest\n -d localhost\n -c GROMACS\n -n 1\n -N 1\n -r %s\n -i gromacs.gmxprep\n'
        ' -o gromacs.gmxlog\n -f %s/submit__prep\n -S ecceSession\n -C prepare\n' % (rundir, rundir))
    r = run([Path(home.home) / 'scripts' / 'gensub', '-v', '-p', rundir / 'subParams'], env=home.env, cwd=rundir)
    if not check(r.returncode == 0, 'the job script is written', r.stdout):
        return None
    run(['sh', 'submit__prep'], cwd=rundir)
    status = (rundir / '.ecce.status').read_text().strip() if (rundir / '.ecce.status').exists() else 'none'
    log = (rundir / 'gromacs.gmxlog').read_text() if (rundir / 'gromacs.gmxlog').exists() else ''
    if not check(status == '0', 'the Prepare job ends with 0', log):
        return None
    return rundir


def mdp_for(task, step, top, more=()):
    dynamics = rt.dyn(500, True) if step != 'optimize' else ''
    model = rt.model(task, dynamics=dynamics, interaction='    <GmxExtraMdp>%s</GmxExtraMdp>\n' % (
        '&#10;'.join(run_lines(top, step) + list(more))))
    r = subprocess.run([str(PARSERS / 'md.gmxtask')], input=model, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    check(r.returncode == 0, '%s: the input is written' % step, r.stderr)
    return r.stdout


def settings(text):
    out = {}
    for line in text.splitlines():
        name, equals, value = line.split(';')[0].partition('=')
        if equals:
            out[name.strip().lower().replace('_', '-')] = ' '.join(value.split())
    return out


def grompp(gmx, folder, step, before, mdp):
    (folder / (step + '.mdp')).write_text(mdp)
    shutil.copy(folder / 'ecceSession.gmxtop', folder / 'system.top')     # grompp goes by the extension
    words = [gmx, 'grompp', '-f', step + '.mdp', '-c', before, '-r', before, '-p', 'system.top', '-n', 'index.ndx',
             '-o', step + '.tpr', '-po', step + '.out.mdp']
    if step == 'dynamics' and (folder / 'equilibrate.cpt').exists():
        words += ['-t', 'equilibrate.cpt']
    r = run(words, cwd=folder)
    return check(r.returncode == 0 and not re.search(r'(?m)^WARNING \d+', r.stdout), '%s: grompp takes it without a warning' % step, r.stdout)


def short(gmx, home, name, folder):
    print('== ' + name)
    rundir = prepare(gmx, home, SYSTEMS[name], folder)
    if not rundir:
        return
    gro, top = rundir / 'ecceSession_prepare.gro', rundir / 'ecceSession.gmxtop'
    if not check(gro.exists() and top.exists(), 'the next step finds structure and topology by their names'):
        return

    def places(path):
        lines = path.read_text().splitlines()
        return [l[:44] for l in lines[2:-1]], [round(float(x), 4) for x in lines[-1].split()[:3]]
    check(places(gro) == places(folder / 'built' / 'conf.gro'), 'no bead and no edge of the box has changed')
    log = (rundir / 'gromacs.gmxlog').read_text()
    beads = int(re.search(r'(?m)^W +(\d+)', top.read_text()).group(1))
    check(re.search(r'ECCE-PREPARE .*\b%d\b' % (4 * beads), log), '%d water beads are reported as %d molecules' % (beads, 4 * beads), log)
    summary, box = (folder / 'built' / 'summary.txt').read_text(), places(gro)[1]
    if name == 'random':
        check(len(set(box)) == 1 and 'Lipids, at random: 32 DPPC.' in summary, 'at random: a cube with both leaflets\' lipids', summary)
        check('150 ns' in summary and 'Not every start ends in a bilayer' in summary, 'it says how long, and that not every start succeeds', summary)
    for step, task in TASKS:
        mdp = mdp_for(task, step, top)
        if step != 'optimize':
            check(settings(mdp).get('pcoupltype', 'isotropic') == ('isotropic' if name == 'random' else 'semiisotropic'),
                  '%s: the pressure is coupled as the start needs it' % step, mdp)
        want, got = settings('\n'.join(run_lines(top, step))), settings(mdp)
        wrong = {k: (v, got.get(k)) for k, v in want.items() if got.get(k) != v}
        check(want and not wrong, '%s: the topology\'s %d settings are in the input' % (step, len(want)), wrong)
        grompp(gmx, rundir, step, gro.name, mdp)


def simulate(gmx, home, name, folder, start, a):
    rundir = prepare(gmx, home, SYSTEMS[name] + 'Seed=%d\n' % start, folder / ('start%d' % start))
    if not rundir:
        return False
    before, top = 'ecceSession_prepare.gro', rundir / 'ecceSession.gmxtop'
    for step, task in TASKS:
        more = {'equilibrate': ['gen-vel = yes', 'gen-seed = %d' % start, 'continuation = no'],
                'dynamics': ['gen-vel = no', 'continuation = yes', 'nsteps = %d' % round(a.ns / 2e-5),
                             'nstxout-compressed = 5000', 'nstlog = 5000', 'nstenergy = 5000']}.get(step, [])
        if not grompp(gmx, rundir, step, before, mdp_for(task, step, top, more)):
            return False
        r = run([gmx, 'mdrun', '-deffnm', step] + a.mdrun.split(), cwd=rundir)
        log = (rundir / (step + '.log')).read_text(errors='replace')
        speed = re.search(r'(?m)^Performance: +(\S+)', log)
        # A single step can do that in a small box (seen with cholesterol) and the run is good; more are a box that jumps.
        jumps = max(text.count('scaling more than') for text in (r.stdout, log))
        if jumps:
            print('    %d of "pressure scaling more than 1%%" in %s' % (jumps, step))
        if not check(r.returncode == 0 and 'LINCS WARNING' not in r.stdout + log and jumps <= 3,
                     '%s runs without a complaint%s' % (step, ', %s ns/day' % speed.group(1) if speed else ''), r.stdout):
            return False
        before = step + '.gro'
    return True


def long_run(gmx, home, name, folder, a):
    """Optimize, Equilibrate and Dynamics as the topology says, from `starts` places of
    the water and velocities, and their mean against the published numbers.  A run that
    is in the folder already is only measured."""
    found = []
    for start in range(1, a.starts + 1):
        print('== %s, start %d' % (name, start), flush=True)
        rundir = folder / ('start%d' % start) / 'prepare'
        if not (rundir / 'dynamics.gro').exists() and not simulate(gmx, home, name, folder, start, a):
            return
        rows = mm.analyse(rundir, 'dynamics', a.begin * 1000, gmx)
        #  Now and then a single water bead goes in among the tails; a pore keeps several there.
        inside = sum(row['core water'] for row in rows) / len(rows)
        check(all(row['upper'] == row['lower'] and row['roughness'] < 0.6 for row in rows) and inside < 0.5,
              'two flat, dry leaflets (%.2f water beads near the middle on average)' % inside)
        found.append([mm.average([row[key] for row in rows]) for key in ('area', 'luzzati', 'phosphate')])
        print('RESULT %s start %d: ' % (name, start) + ', '.join(
            '%s %.4f +- %.4f' % (key, value[0], value[1] or 0) for key, value in zip(('area', 'Luzzati', 'PO4-PO4'), found[-1])), flush=True)
    for what, i in (('area per lipid', 0), ('Luzzati thickness', 1)):
        if name in PUBLISHED:
            mean, theirs = sum(one[i][0] for one in found) / len(found), PUBLISHED[name][i]
            check(abs(mean / theirs - 1) < ALLOWED, '%s: %s %.3f, published %.3f (%+.1f %%)' % (name, what, mean, theirs, 100 * (mean / theirs - 1)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--long', choices=sorted(SYSTEMS))
    ap.add_argument('--out')
    ap.add_argument('--starts', type=int, default=3)
    ap.add_argument('--ns', type=float, default=30)
    ap.add_argument('--begin', type=float, default=10)
    ap.add_argument('--mdrun', default='-ntmpi 1 -ntomp 4 -pin off')
    a = ap.parse_args()
    if a.long and not a.out:
        ap.error('--long needs --out')
    gmx = os.environ.get('GMX') or shutil.which('gmx')
    if not gmx:
        print('no gmx here')
        return 77
    with tempfile.TemporaryDirectory(prefix='martini-', dir=os.environ.get('MARTINI_TMP')) as tmp:
        home = rt.Home(tmp, gmx)
        if a.long:
            long_run(gmx, home, a.long, Path(a.out).resolve(), a)
            print('%d failed' % len(failures) if failures else 'all passed')
            return bool(failures)
        for name in SYSTEMS:
            short(gmx, home, name, Path(tmp) / name)
    print('%d failed' % len(failures) if failures else 'all passed')
    return bool(failures)


if __name__ == '__main__':
    sys.exit(main())
