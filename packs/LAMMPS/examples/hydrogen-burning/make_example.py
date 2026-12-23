#!/usr/bin/env python3
"""Hydrogen burning, the class example of ReaxFF (#1177), from a real run.

  make_example.py --input       write hydrogen_burning.lmpin and .xyz again (no LAMMPS)
  make_example.py OUTDIR        run it and put the results in OUTDIR (new)
  make_example.py OUTDIR --ps 1 a short trial; not the example
  make_example.py --store OUTDIR  thin the results in OUTDIR into results/ (no LAMMPS)

The run needs an lmp with the REAXFF package first on PATH and LAMMPS's
potential files (LAMMPS_POTENTIALS if they are not in a usual place).
Exit status 3: the run is sound but no water formed, so there is no example.
"""
import argparse
import math
import os
import random
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(REPO / 'tests/lammps'))
from reaxff_test import job                           # noqa: E402
from systems import deck, thermo                      # noqa: E402

INPUT = HERE / 'hydrogen_burning.lmpin'
STRUCTURE = HERE / 'hydrogen_burning.xyz'   # for tools/examples/make_launched_example.py
RESULTS = HERE / 'results'
LIMIT = 1000000            # bytes, all of results/
BOX = 17.0                 # Angstrom; 0.24 g/cm3
HYDROGEN, OXYGEN = 40, 20
STEP = 0.1                 # fs; 0.25 is too long for H atoms at 3500 K
SAMPLES = 100


def gas():
    """The molecules in random order and direction on a 4 x 4 x 4 grid."""
    rng = random.Random(1177)
    places = [(i, j, k) for i in range(4) for j in range(4) for k in range(4)]
    rng.shuffle(places)
    atoms = []
    for n, place in enumerate(places[:HYDROGEN + OXYGEN]):
        symbol, bond = ('H', 0.74) if n < HYDROGEN else ('O', 1.21)
        z, phi = rng.uniform(-1, 1), rng.uniform(0, 2 * math.pi)
        r = math.sqrt(1 - z * z)
        way = (r * math.cos(phi), r * math.sin(phi), z)
        centre = [(p + 0.5) * BOX / 4 for p in place]
        for sign in (-0.5, 0.5):
            atoms.append((symbol, [round(c + sign * bond * w, 4) for c, w in zip(centre, way)]))
    return atoms, [[BOX, 0, 0], [0, BOX, 0], [0, 0, BOX]]


def structure():
    atoms, cell = gas()
    return '%d\nLattice="%s"\n' % (len(atoms), ' '.join('%.4f' % x for v in cell for x in v)) + ''.join(
        '%s %.4f %.4f %.4f\n' % ((a,) + tuple(r)) for a, r in atoms)


def makeInput(folder, ps=100.0):
    steps = int(round(ps * 1000 / STEP))
    atoms, cell = gas()
    text, err = deck(folder, atoms, cell, 'Molecular Dynamics', theory='ReaxFF', Potential='ffield.reax.cho',
                     Ensemble='NVT', Temperature=3500, ReactiveTimeStep=STEP, Steps=steps,
                     FrameEvery=max(1, steps // SAMPLES), Seed=1177)
    if text is None:
        sys.exit(err)
    return text.replace('# test\n', '# Hydrogen burning\n', 1)


def species(path):
    """[(step, {formula: number})] of lammps.species."""
    names, out = [], []
    for line in path.read_text().splitlines():
        words = line.lstrip('# ').split()
        if words[:1] == ['Timestep']:
            names = words[3:]
        elif words:
            out.append((int(words[0]), dict(zip(names, map(int, words[3:])))))
    return out


def atomsIn(counts):
    total = {'H': 0, 'O': 0}
    for name, number in counts.items():
        for symbol, n in re.findall(r'([A-Z][a-z]?)(\d*)', name):
            total[symbol] += number * int(n or 1)
    return total


def summary(folder, log, seconds):
    """What the run gave, all of it read from its files."""
    found = species(folder / 'lammps.species')
    for step, counts in found:
        if atomsIn(counts) != {'H': 2 * HYDROGEN, 'O': 2 * OXYGEN}:
            sys.exit('the molecules of step %d do not add up: %s' % (step, counts))
    lines = ['LAMMPS: ' + (re.search(r'LAMMPS \(.*\)', log) or [''])[0], 'Wall time: %.0f s' % seconds]
    for what, (step, counts) in (('First', found[0]), ('Last', found[-1])):
        lines.append('%s sample, %g ps: %s' % (what, step * STEP / 1000, ', '.join(
            '%d %s' % (n, name) for name, n in sorted(counts.items(), key=lambda c: -c[1]))))
    water = [step for step, counts in found if counts.get('H2O')]
    lines.append('First H2O in the sample at %g ps' % (water[0] * STEP / 1000) if water else 'No H2O')
    seen = sorted({name for _, counts in found for name in counts})
    lines.append('All molecules seen: ' + ', '.join(seen))
    energy = [row['PotEng'] for row in thermo(log) if 'PotEng' in row]
    if len(energy) > 10:
        tenth = len(energy) // 10
        lines.append('Potential energy, mean of the last tenth less that of the first: %.0f kcal/mol for the box' % (
            sum(energy[-tenth:]) / tenth - sum(energy[:tenth]) / tenth))
    if water and water[0] and len(energy) > 10:
        lines.append(perWater(found, thermo(log), water[0]))
    return '\n'.join(lines) + '\n', bool(water)


def perWater(found, rows, first):
    """The energy released for each water. Water forms within the first tenth
    already, so the start is the time up to the last sample without any."""
    dry = max(step for step, _ in found if step < first)
    late = 0.9 * found[-1][0]
    start = [r['PotEng'] for r in rows if r['Step'] <= dry]
    end = [r['PotEng'] for r in rows if r['Step'] > late]
    made = [counts.get('H2O', 0) for step, counts in found if step > late]
    change, made = sum(end) / len(end) - sum(start) / len(start), sum(made) / len(made)
    return ('Potential energy, mean of the last tenth less that before the first H2O (0 to %g ps): '
            '%.0f kcal/mol for the box; H2O in the last tenth: %.1f; for each %.1f kcal/mol, %.0f kJ/mol' % (
                dry * STEP / 1000, change, made, change / made, 4.184 * change / made))


def thinLog(log, every):
    """LOG with the energies of each EVERYth step only, still a LAMMPS log."""
    out, inside = [], False
    for line in log.splitlines():
        words = line.split()
        if words[:1] == ['Step']:
            inside = True
        elif line.startswith('Loop time'):
            inside = False
        elif inside and words and words[0].isdigit() and int(words[0]) % every:
            continue
        # The folder of lmp on the computer that ran it is nobody's business.
        out.append(re.sub(r'(LAMMPS path: ).*/', r'\1', line))
    return '\n'.join(out) + '\n'


def thinFrames(text, most=SAMPLES + 1):
    """At most MOST evenly spaced frames, the first and the last among them."""
    frames = ['ITEM: TIMESTEP' + f for f in text.split('ITEM: TIMESTEP')[1:]]
    every = 1
    while len(frames[::every]) > most or (len(frames) - 1) % every:
        every += 1
    return ''.join(frames[::every]), len(frames[::every]), len(frames)


def store(out):
    """results/ from the run in OUT; the numbers of its summary are of the whole run."""
    run = out / 'run'
    log = (run / 'lammps.lmpout').read_text()
    steps = int(re.search(r'(?m)^run (\d+)', INPUT.read_text()).group(1))
    if thermo(log)[-1]['Step'] != steps:
        sys.exit('%s is not the run of %s, which has %d steps' % (run, INPUT.name, steps))
    seconds = float(re.search(r'Wall time: (\d+)', (out / 'summary.txt').read_text()).group(1))
    text, water = summary(run, log, seconds)
    if not water:
        sys.exit('no water formed: not an example')
    every = steps // 1000
    frames, kept, had = thinFrames((run / 'lammps.lammpstrj').read_text())
    text += 'Kept here: energies of every %dth step, %d of %d frames, all samples of the molecules\n' % (
        every, kept, had)
    files = {'lammps.lmpout': thinLog(log, every), 'lammps.lammpstrj': frames,
             'lammps.species': (run / 'lammps.species').read_text(), 'summary.txt': text}
    size = sum(len(t.encode()) for t in files.values())
    if size > LIMIT:
        sys.exit('%d bytes are too many to store' % size)
    RESULTS.mkdir(exist_ok=True)
    for name, t in files.items():
        (RESULTS / name).write_text(t)
    print(text + '%d bytes in %s' % (size, RESULTS))
    return 0


def main():
    args = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    args.add_argument('outdir', nargs='?')
    args.add_argument('--input', action='store_true')
    args.add_argument('--store', action='store_true')
    args.add_argument('--ps', type=float, default=100.0)
    args = args.parse_args()
    if not args.input and not args.outdir:
        sys.exit('name a new folder for the results, or --input')
    if args.input:
        with tempfile.TemporaryDirectory() as top:
            INPUT.write_text(makeInput(Path(top) / 'deck'))
        STRUCTURE.write_text(structure())
        return 0
    if args.store:
        return store(Path(args.outdir).resolve())
    if not shutil.which('lmp'):
        sys.exit('no lmp on PATH')
    out = Path(args.outdir).resolve()
    out.mkdir(parents=True)                # never into a folder with other results
    text = makeInput(out / 'deck', args.ps)
    shutil.rmtree(str(out / 'deck'))
    if args.ps == 100.0 and text != INPUT.read_text():
        sys.exit('the generator no longer writes %s; run --input and look at the difference' % INPUT.name)
    start = time.time()
    status, log = job(out / 'run', text)
    if 'ERROR' in log or not re.search(r'(?m)^quit', log):
        sys.exit('the run failed (status %d); the end of its log:\n%s' % (status, log[-2000:]))
    text, water = summary(out / 'run', log, time.time() - start)
    (out / 'summary.txt').write_text(text)
    shutil.copy(str(HERE / 'about.txt'), str(out))
    print(text + 'The files are in %s' % (out / 'run'))
    return 0 if water else 3


if __name__ == '__main__':
    sys.exit(main())
