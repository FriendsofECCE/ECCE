#!/usr/bin/env python3
"""GROMACS takes the Martini 3 bilayer (#1201): grompp without a warning, a small
bilayer minimises, runs a few ps and is still two dry leaflets.  Exit 77
without gmx.  Numbers against the published ones need a run of 100 ns or more.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PARSERS = Path(__file__).resolve().parents[2] / 'packs' / 'MARTINI' / 'parsers'
sys.path.insert(0, str(PARSERS))
import martini_membrane as mm         # noqa: E402


SYSTEMS = {'POPC and POPG': (['--lipids', 'POPC:24,POPG:8', '--salt', '0.15'], 32, 32),
           'each leaflet its own, with cholesterol': (['--upper', 'POPC:22,CHOL:12', '--lower', 'POPE:24,POPG:8'], 34, 32)}


def run(gmx, words, upper, lower):
    with tempfile.TemporaryDirectory(prefix='martini-', dir=os.environ.get('MARTINI_TMP')) as tmp:
        subprocess.run([sys.executable, str(PARSERS / 'martini_bilayer.py'), *words, '--ns', '0.2', '--out', tmp], check=True)
        for name in ('settle', 'equilibrate'):
            mdp = Path(tmp) / (name + '.mdp')
            mdp.write_text(re.sub(r'(?m)^nsteps .*', 'nsteps = 5000', mdp.read_text()))
        job = subprocess.run(['sh', 'run.sh'], cwd=tmp, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             env=dict(os.environ, GMX=gmx, MDRUN='-ntmpi 1 -ntomp 2 -pin off'))
        if job.returncode:
            print(job.stdout[-3000:])
            return False
        rows = mm.analyse(tmp, 'production', 0, gmx)
        last = rows[-1]
        print(last)
        #  Others, about the machine's load for example, are shown and not counted.
        for line in job.stdout.split('\n'):
            if 'WARNING' in line:
                print(line)
        good = {'no grompp warning': not re.search(r'(?m)^WARNING \d+ \[', job.stdout),
                'no LINCS warning': 'LINCS WARNING' not in job.stdout,
                'the minimisation converged': 'converged to' in job.stdout,
                'the lipids stay in their leaflets': (last['upper'], last['lower']) == (upper, lower),
                'dry inside': last['core water'] == 0,
                'flat': last['roughness'] < 0.5,
                'area per lipid between 0.4 and 0.75 nm^2': 0.4 < last['area'] < 0.75}
        for what, ok in good.items():
            print('ok  ' if ok else 'FAIL', what)
        return all(good.values())


def assemble(gmx):
    """--random: every step of the self-assembly, the anisotropic last one too, is
    taken without a warning and runs; far too short for a bilayer."""
    with tempfile.TemporaryDirectory(prefix='martini-', dir=os.environ.get('MARTINI_TMP')) as tmp:
        subprocess.run([sys.executable, str(PARSERS / 'martini_bilayer.py'), '--random', '--lipids', 'DPPC:16', '--water', '12',
                        '--temperature', '323.15', '--ns', '0.2', '--out', tmp], check=True)
        job = subprocess.run(['sh', 'run.sh'], cwd=tmp, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             env=dict(os.environ, GMX=gmx, MDRUN='-ntmpi 1 -ntomp 2 -pin off'))
        good = {'every step runs': job.returncode == 0 and (Path(tmp) / 'relax.gro').exists(),
                'no grompp warning': not re.search(r'(?m)^WARNING \d+ \[', job.stdout)}
        for what, ok in good.items():
            print('ok  ' if ok else 'FAIL', what)
        if not all(good.values()):
            print(job.stdout[-3000:])
        return all(good.values())


def main():
    gmx = os.environ.get('GMX') or shutil.which('gmx')
    if not gmx:
        print('no gmx here')
        return 77
    done = []
    for title, system in SYSTEMS.items():
        print(title)
        done.append(run(gmx, *system))
    print('lipids and water at random')
    done.append(assemble(gmx))
    return not all(done)


if __name__ == '__main__':
    sys.exit(main())
