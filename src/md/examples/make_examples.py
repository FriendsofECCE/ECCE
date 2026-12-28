#!/usr/bin/env python3
"""The General Chemistry examples of ECCE-MD (#1183): inputs, runs and checks.

  make_examples.py --inputs                write <example>/eccemd.mdin again
  make_examples.py --check                 are they what ai.eccemd writes now?
  make_examples.py OUTDIR --program ecce-md --mdanalysis mdanalysis [NAME...]
                                           run them in OUTDIR/<example> (new), as
                                           ECCE's job does, and check the numbers
  make_examples.py OUTDIR ... --seeds 6    six starts of each, in <example>-seed<n>:
                                           how much a number varies from run to run
  make_examples.py --thin eccemd.gro       keep evenly spaced frames, below 0.55 MB

--check needs Python only; the runs need numpy, take 10 s to about 2 minutes each
on two cores (--threads), and fail when a number is out of its range or still
drifts: the first and the second half of production must agree.
"""
import argparse
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.dont_write_bytecode = True
sys.path[:0] = [str(REPO / 'tests/lammps'), str(REPO / 'scripts/parsers')]
from systems import fcc, frag                                   # noqa: E402

THEORY = ('Cutoff', 'Copies', 'Density')
ARGON = [('Ar', [0, 0, 0])]
NOBLE = [(s, [6 * i, 0, 0]) for i, s in enumerate(('Ne', 'Ar', 'Kr', 'Xe'))]
WATER = [('O', [0, 0, 0]), ('H', [0.7572, 0, 0.5865]), ('H', [-0.7572, 0, 0.5865])]
CRYSTAL = fcc(['Ar'], 5.33, 4)


def every(steps, **settings):
    """An equilibration of a quarter of the steps, then the steps; 101 frames in all,
    and an energy line with each: ECCE then draws both."""
    interval = steps // 80
    return dict(settings, EquilibrationSteps=steps // 4, Steps=steps, ThermoEvery=interval, FrameEvery=interval)


# name: title, atoms, cell, settings of Theory and Runtype Details
EXAMPLES = {
    'argon-gas': ('Argon gas', ARGON, None, every(200000, Copies=256, Density=0.032, Temperature=300)),
    'argon-gas-120K': ('Argon gas at 120 K', ARGON, None, every(200000, Copies=256, Density=0.032, Temperature=120)),
    'argon-gas-1000K': ('Argon gas at 1000 K', ARGON, None, every(200000, Copies=256, Density=0.032, Temperature=1000)),
    'argon-liquid': ('Liquid argon', ARGON, None, every(80000, Copies=256, Density=1.38, Temperature=90)),
    'argon-solid': ('Solid argon', CRYSTAL[0], CRYSTAL[1], every(80000, Temperature=40)),
    'water-liquid': ('Liquid water', WATER, None,
                     every(40000, Copies=216, Density=1.0, Ensemble='NPT', Temperature=298, Pressure=1)),
    'noble-gas-speeds': ('Speeds of four noble gases', NOBLE, None,
                         every(200000, Copies=256, Density=0.055, Temperature=300)),
}


def deck(name):
    title, atoms, cell, settings = EXAMPLES[name]
    text = 'title: %s\nCategory: FF\nTheory: BuiltIn\nRunType: Molecular Dynamics\nCharge: 0\n' % title
    for key, value in settings.items():
        text += 'ES.%s.ECCEMD.%s: %s\n' % ('Theory' if key in THEORY else 'Runtype', key, value)
    parsers = REPO / 'scripts/parsers'
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        (folder / 'x.param').write_text(text)
        (folder / 'x.frag').write_text(frag(atoms, cell))
        (folder / 'eccemd.mdin').write_bytes((parsers / 'eccemd.tpl').read_bytes())
        subprocess.run([sys.executable, str(parsers / 'ai.eccemd'), '-p', '-f', '-n', 'x', '-t', 'eccemd.mdin'],
                       cwd=tmp, check=True)
        return (folder / 'eccemd.mdin').read_bytes()


def thin(path, limit=550000):
    lines = path.read_text().splitlines(True)
    size = int(lines[1]) + 3
    frames = [''.join(lines[i:i + size]) for i in range(0, len(lines), size)]
    n = 1
    while sum(map(len, frames[::n])) > limit or (len(frames) - 1) % n:
        n += 1
    path.write_text(''.join(frames[::n]))
    print('%s: %d of %d frames' % (path, len(frames[::n]), len(frames)))


def run(name, folder, seed, a):
    """One example as ECCE's job runs it; the seconds the simulation took."""
    folder.mkdir(parents=True)
    text = (HERE / name / 'eccemd.mdin').read_text()
    (folder / 'eccemd.mdin').write_text(text.replace('\nseed 1\n', '\nseed %d\n' % seed))
    start = time.time()
    with open(folder / 'eccemd.mdout', 'w') as out:
        subprocess.run([str(a.program.resolve()), '--threads', str(a.threads), 'eccemd.mdin'],
                       cwd=str(folder), stdout=out, stderr=subprocess.STDOUT, check=True)
    seconds = time.time() - start
    with open(folder / 'ecce_md.out', 'w') as out:
        subprocess.run([str(a.mdanalysis.resolve()), '--eccemd', 'eccemd.mdin', '--traj', 'eccemd.gro',
                        '--out', 'ecce-parse-md.txt'], cwd=str(folder), stdout=out, stderr=subprocess.STDOUT, check=True)
    return seconds


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('outdir', nargs='?', type=Path)
    p.add_argument('names', nargs='*', metavar='NAME')
    p.add_argument('--inputs', action='store_true')
    p.add_argument('--check', action='store_true')
    p.add_argument('--thin', type=Path)
    p.add_argument('--program', type=Path)
    p.add_argument('--mdanalysis', type=Path)
    p.add_argument('--threads', type=int, default=2)
    p.add_argument('--seeds', type=int, default=1)
    a = p.parse_args()
    if a.thin:
        return thin(a.thin)
    if a.inputs or a.check:
        old = []
        for name in EXAMPLES:
            path, text = HERE / name / 'eccemd.mdin', deck(name)
            if a.inputs:
                path.parent.mkdir(exist_ok=True)
                path.write_bytes(text)
            # git may have changed the line ends
            elif path.read_bytes().replace(b'\r\n', b'\n') != text.replace(b'\r\n', b'\n'):
                old.append(name)
        return 'not what ai.eccemd writes: %s (--inputs, and read the diff)' % ', '.join(old) if old else None
    if not (a.outdir and a.program and a.mdanalysis):
        p.error('OUTDIR, --program and --mdanalysis are needed for the runs')
    if set(a.names) - set(EXAMPLES):
        p.error('the examples are ' + ', '.join(EXAMPLES))
    import check_examples
    bad = 0
    for name in a.names or EXAMPLES:
        runs = []
        for seed in range(1, a.seeds + 1):
            folder = a.outdir / (name if a.seeds == 1 else '%s-seed%d' % (name, seed))
            print('%s: %.0f s' % (folder.name, run(name, folder, seed, a)))
            wrong, found = check_examples.check(name, folder, a.mdanalysis.resolve())
            bad += wrong
            runs.append(found)
            sys.stdout.flush()
        if a.seeds > 1:
            check_examples.spread(name, runs)
    return 1 if bad else None


if __name__ == '__main__':
    os.environ.setdefault('PYTHONDONTWRITEBYTECODE', '1')
    sys.exit(main())
