#!/usr/bin/env python3
"""Short LAMMPS runs of ai.lammps' decks, checked against independent numbers (#1173).

    tests/lammps/runs_test.py        (exit 77 without lmp)

  * the starting energy of a mixed crystal in a tilted cell equals a direct sum
    over lattice images written here, in both unit styles;
  * a dimer relaxes to r = 2^(1/6) sigma and E = -epsilon;
  * a crystal relaxed with its cell is at the minimum of the direct sum;
  * NVE conserves the energy, and half the starting temperature is left (the
    other half went into the harmonic crystal's potential energy);
  * NVT keeps the thermostat's temperature, NPT the barostat's pressure;
  * gensub's job script does the same with one and two processes.
"""
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import ARGON, REPO, Checker, deck, fcc, run, thermo    # noqa: E402

check = Checker()
MD, MIN = 'Molecular Dynamics', 'Geometry'
LJ = {'Ar': (0.238, 3.405), 'Kr': (0.318, 3.65)}
BOTH = '; '.join('%s %g %g' % ((k,) + v) for k, v in LJ.items())
KCAL_PER_EV = 23.060549


def directSum(atoms, cell, cutoff):
    """Lennard-Jones energy per cell, kcal/mol, arithmetic sigma and geometric
    epsilon, cut at the cutoff, with the usual tail integral."""
    a, b, c = cell
    volume = abs(sum(a[i] * (b[(i + 1) % 3] * c[(i + 2) % 3] - b[(i + 2) % 3] * c[(i + 1) % 3]) for i in range(3)))
    n = [int(cutoff / min(math.sqrt(sum(x * x for x in v)) for v in cell)) + 3] * 3
    images = [[i * a[k] + j * b[k] + l * c[k] for k in range(3)]
              for i in range(-n[0], n[0] + 1) for j in range(-n[1], n[1] + 1) for l in range(-n[2], n[2] + 1)]
    energy = 0.0
    for s1, r1 in atoms:
        for s2, r2 in atoms:
            eps, sig = math.sqrt(LJ[s1][0] * LJ[s2][0]), (LJ[s1][1] + LJ[s2][1]) / 2
            for t in images:
                d2 = sum((r2[k] + t[k] - r1[k]) ** 2 for k in range(3))
                if 1e-9 < d2 < cutoff * cutoff:
                    x = (sig * sig / d2) ** 3
                    energy += 0.5 * 4 * eps * (x * x - x)
            q = (sig / cutoff) ** 3
            energy += 8 * math.pi / 3 / volume * eps * sig ** 3 * (q ** 3 / 3 - q)
    return energy


def mean(values):
    return sum(values) / len(values)


def gpus(top):
    """The options for GPUs, by what a program says it was built with; no GPU is needed."""
    said = {'kokkos': ('GPU package API: OpenCL\nKOKKOS package API: CUDA Serial', '-k on g 2 -sf kk'),
            'gpu': ('GPU package API: CUDA\nKOKKOS package API: OpenMP', '-sf gpu -pk gpu 2'),
            'none': ('OPENMP package API: OpenMP', None)}
    for name, (api, options) in said.items():
        folder = top / ('gpu-' + name)
        (folder / 'user/.ECCE').mkdir(parents=True)
        (folder / 'lammps.lmpin').write_text('run 1\nquit\n# ecce-data begin\n# ecce-data end\n')
        lmp = folder / 'lmp'
        lmp.write_text('#!/bin/sh\nif [ "$1" = -h ]; then echo "%s"; else echo "$*" > ran; echo done > lammps.lmpout; fi\n' % api)
        lmp.chmod(0o755)
        (folder / 'user/.ECCE/CONFIG.localhost').write_text('LAMMPS: /nowhere/lmp\nLAMMPSGpu: %s\n' % lmp)
        env = dict(os.environ, ECCE_HOME=str(REPO), HOME=str(folder / 'user'), ECCE_REALUSERHOME=str(folder / 'user'))
        for argv in ([sys.executable, str(REPO / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell', '-c', 'LAMMPS', '-G', '2',
                      '-r', str(folder), '-i', 'lammps.lmpin', '-o', 'lammps.lmpout', '-f', 'submit__lammps'],
                     ['sh', 'submit__lammps']):
            subprocess.run(argv, cwd=str(folder), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        log = (folder / 'lammps.lmpout').read_text()
        if options:
            ran = (folder / 'ran').read_text() if (folder / 'ran').exists() else log
            check(ran.startswith(options + ' -in lammps.lmpin'), 'GPUs with a %s build' % name, ran)
        else:
            check(not (folder / 'ran').exists() and 'has no GPU support' in log and 'Final exit status = 0' not in log,
                  'GPUs with a build without them: one sentence, no run', log)


def main():
    lmp = shutil.which('lmp')
    top = Path(tempfile.mkdtemp(prefix='lammps-runs-'))
    gpus(top)
    if not lmp:
        shutil.rmtree(str(top), ignore_errors=True)
        print('note  lmp (LAMMPS) is not installed: the GPU options only')
        return check.finish()

    def job(name, atoms, cell, runtype, **settings):
        text, err = deck(top / name, atoms, cell, runtype, **settings)
        if not check(text is not None, name + ': deck', err):
            return []
        rc, log, out = run(lmp, top / name, text)
        rows = thermo(log)
        check(rc == 0 and rows and re.search('(?m)^quit', log), name + ': LAMMPS ran to the end', log + out)
        return rows

    try:
        atoms = [('Ar', [0.1, 0.2, 0.3]), ('Kr', [3.4, 2.9, 0.4]), ('Ar', [0.3, 3.1, 3.6]), ('Kr', [4.6, 0.5, 4.0])]
        tilted = [[7.0, 0, 0], [1.5, 6.4, 0], [-0.8, 1.1, 7.3]]
        turned = [[v[1], v[2], v[0]] for v in tilted]          # the same cell with its axes renamed
        want = directSum(atoms, tilted, 9.0)
        common = dict(LJParameters=BOTH, Cutoff=9.0, Ensemble='NVE', Temperature=0, Steps=1, ThermoEvery=1)
        got = job('mixed-real', atoms, tilted, MD, **common)
        check(got and abs(got[0]['PotEng'] - want) < 1e-6 * abs(want),
              'energy %.6f kcal/mol is the direct sum %.6f' % (got[0]['PotEng'] if got else 0, want))
        got = job('mixed-metal', atoms, tilted, MD, Units='metal', **common)
        check(got and abs(got[0]['PotEng'] * KCAL_PER_EV - want) < 1e-6 * abs(want), 'the same energy in metal units')
        got = job('mixed-turned', [(s, [r[1], r[2], r[0]]) for s, r in atoms], turned, MD, **common)
        check(got and abs(got[0]['PotEng'] - want) < 1e-6 * abs(want), 'the same energy for the turned cell')

        got = job('dimer', [('Ar', [0, 0, 0]), ('Ar', [3.4, 1.5, 0])], None, MIN, LJParameters=ARGON, EnergyTolerance=0,
                  ForceTolerance=1e-7)
        frames = (top / 'dimer/lammps.lammpstrj').read_text().split('ITEM: ATOMS')[-1].splitlines()[1:3]
        (r1, r2) = [[float(x) for x in f.split()[2:5]] for f in frames]
        r = math.dist(r1, r2)
        check(abs(r - 2 ** (1 / 6) * 3.405) < 1e-4 and abs(got[-1]['PotEng'] + 0.238) < 1e-7,
              'dimer: r = %.5f A is 2^(1/6) sigma, E = %.6f is -epsilon' % (r, got[-1]['PotEng']))

        atoms, cell = fcc(['Ar'], 5.6, 1)
        got = job('cell', atoms, cell, MIN, LJParameters=ARGON, Cutoff=8.7, RelaxCell=1, EnergyTolerance=0,
                  ForceTolerance=1e-6)
        a = got[-1]['Lx']
        e = [directSum(*fcc(['Ar'], a + d, 1), cutoff=8.7) for d in (-0.02, 0, 0.02)]
        check(abs(got[-1]['PotEng'] - e[1]) < 1e-5 and e[0] > e[1] < e[2] and 5.0 < a < 5.5,
              'relaxed cell: a = %.4f A is the minimum of the direct sum' % a, (got[-1], e))

        atoms, cell = fcc(['Ar'], 5.3, 4)
        md = dict(LJParameters=ARGON, Cutoff=10.25, TimeStep=4, ThermoEvery=10)
        got = job('nve', atoms, cell, MD, Ensemble='NVE', Temperature=30, Steps=3000, **md)
        half = len(got) // 2
        total = [row['TotEng'] for row in got]
        drift = abs(mean(total[half:]) - mean(total[:half]))
        kinetic = mean([row['KinEng'] for row in got])
        check(drift < 0.01 * kinetic and max(total) - min(total) < 0.05 * kinetic,
              'NVE: the energy drifts %.4f and spreads %.4f, kinetic %.2f kcal/mol' % (
                  drift, max(total) - min(total), kinetic))
        t = mean([row['Temp'] for row in got[half:]])
        check(abs(t - 15) < 1.5, 'NVE: %.1f K of the 30 K start is left (harmonic: 15)' % t)

        got = job('nvt', atoms, cell, MD, Ensemble='NVT', Temperature=60, Steps=6000, **md)
        t = mean([row['Temp'] for row in got[len(got) // 3:]])
        check(abs(t - 60) < 3, 'NVT: mean temperature %.1f K for 60' % t)

        got = job('npt', atoms, cell, MD, Ensemble='NPT', Temperature=60, Pressure=1000, Steps=8000, **md)
        late = got[len(got) // 3:]
        p, t = mean([row['Press'] for row in late]) * 1.01325, mean([row['Temp'] for row in late])
        check(abs(p - 1000) < 100 and abs(t - 60) < 3, 'NPT: mean pressure %.0f bar for 1000, temperature %.1f K' % (p, t))

        text, _ = deck(top / 'job', *fcc(['Ar'], 5.3, 3), runtype=MD, LJParameters=ARGON, Cutoff=7.0, Ensemble='NVE',
                       Temperature=60, Steps=100)
        base = None
        for ranks in ('1', '2') if shutil.which('mpirun') else ('1',):
            folder = top / ('job' + ranks)
            shutil.copytree(str(top / 'job'), str(folder))
            user = top / 'user'
            (user / '.ECCE').mkdir(parents=True, exist_ok=True)
            (user / '.ECCE/CONFIG.localhost').write_text('LAMMPS: %s\n' % lmp)
            env = dict(os.environ, ECCE_HOME=str(REPO), HOME=str(user), ECCE_REALUSERHOME=str(user),
                       OMPI_ALLOW_RUN_AS_ROOT='1', OMPI_ALLOW_RUN_AS_ROOT_CONFIRM='1',
                       OMPI_MCA_rmaps_base_oversubscribe='1')
            made = subprocess.run([sys.executable, str(REPO / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell',
                                   '-c', 'LAMMPS', '-n', ranks, '-r', str(folder), '-i', 'lammps.lmpin',
                                   '-o', 'lammps.lmpout', '-f', 'submit__lammps'], cwd=str(folder), env=env,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
            script = folder / 'submit__lammps'
            if not check(made.returncode == 0 and script.exists(), 'gensub writes the script, %s process(es)' % ranks,
                         made.stdout):
                continue
            subprocess.run(['sh', 'submit__lammps'], cwd=str(folder), env=env, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, timeout=300)
            log = (folder / 'lammps.lmpout').read_text()
            rows = thermo(log)
            check('Final exit status = 0' in log and len(rows) == 2 and
                  'on %s procs' % ranks in log,
                  'the job script runs LAMMPS on %s process(es)' % ranks, log)
            base = base or rows
            check(rows and abs(rows[-1]['TotEng'] - base[-1]['TotEng']) < 1e-4 * abs(base[-1]['TotEng']),
                  'the same total energy on %s' % ranks)
        # one step is not enough for a stretched dimer: "not converged"
        folder = top / 'short'
        deck(folder, [('Ar', [0, 0, 0]), ('Ar', [4.4, 0, 0])], None, MIN, LJParameters=ARGON, MaxSteps=1)
        subprocess.run([sys.executable, str(REPO / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell', '-c', 'LAMMPS',
                        '-r', str(folder), '-i', 'lammps.lmpin', '-o', 'lammps.lmpout', '-f', 'submit__lammps'],
                       cwd=str(folder), env=env, stdout=subprocess.DEVNULL)
        subprocess.run(['sh', 'submit__lammps'], cwd=str(folder), env=env, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, timeout=300)
        log = (folder / 'lammps.lmpout').read_text()
        check('Final exit status = 241' in log, 'a minimisation that ran out of steps is not converged', log)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
