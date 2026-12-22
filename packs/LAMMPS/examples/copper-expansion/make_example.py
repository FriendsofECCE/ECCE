#!/usr/bin/env python3
"""The thermal expansion of copper, a class example of EAM (#1481), from real runs.

  make_example.py --input    write copper_300K.lmpin again (no LAMMPS)
  make_example.py OUTDIR     run the four temperatures and put the results in OUTDIR (new)

The runs need lmp with the MANYBODY package first on PATH and LAMMPS's
potential files. The inputs differ in the temperature only.
"""
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(REPO / 'tests/lammps'))
from metals_test import crystal                       # noqa: E402
from reaxff_test import job                           # noqa: E402
from systems import deck, thermo                      # noqa: E402

INPUT = HERE / 'copper_300K.lmpin'
CELLS = 5                  # 5 x 5 x 5 cubes, 500 atoms
TEMPERATURES = (300, 600, 900, 1200)
STEP, STEPS = 2.0, 20000   # fs; the first quarter is left out of the means


def makeInput(folder, temperature):
    atoms, cell = crystal(['Cu'], 'fcc', 3.615, CELLS)
    text, err = deck(folder, atoms, cell, 'Molecular Dynamics', theory='EAM', Potential='Cu_mishin1.eam.alloy',
                     Ensemble='NPT', Temperature=temperature, TimeStep=STEP, Steps=STEPS, ThermoEvery=20,
                     FrameEvery=200, Seed=1481)
    if text is None:
        sys.exit(err)
    return text.replace('# test\n', '# Thermal expansion of copper, %d K\n' % temperature, 1)


def lattice(log):
    """(mean lattice constant, mean temperature, standard error of the first)."""
    rows = thermo(log)
    rows = rows[len(rows) // 4:]
    a = [r['Lx'] / CELLS for r in rows]
    # Five blocks: samples 40 fs apart are not independent.
    size = len(a) // 5
    blocks = [sum(a[i * size:(i + 1) * size]) / size for i in range(5)]
    mean = sum(blocks) / 5
    error = (sum((b - mean) ** 2 for b in blocks) / 20) ** 0.5
    return mean, sum(r['Temp'] for r in rows) / len(rows), error


def summary(found):
    """FOUND: [(set temperature, lattice(log))]."""
    lines = ['T / K   mean T / K   a / A     standard error / A']
    lines += ['%-7g %-12.0f %.4f    %.4f' % (t, mean, a, error) for t, (a, mean, error) in found]
    (t0, (a0, _, _)), (t1, (a1, _, _)) = found[0], found[-1]
    lines.append('Mean linear expansion, %g to %g K: %.1f x 10^-6 per K' % (t0, t1, 1e6 * (a1 - a0) / a0 / (t1 - t0)))
    return '\n'.join(lines) + '\n'


def main(args):
    if len(args) != 1:
        sys.exit(__doc__)
    if args[0] == '--input':
        with tempfile.TemporaryDirectory() as top:
            INPUT.write_text(makeInput(Path(top) / 'deck', TEMPERATURES[0]))
        return 0
    if not shutil.which('lmp'):
        sys.exit('no lmp on PATH')
    out = Path(args[0]).resolve()
    out.mkdir(parents=True)                # never into a folder with other results
    found, start = [], time.time()
    for t in TEMPERATURES:
        text = makeInput(out / 'deck', t)
        shutil.rmtree(str(out / 'deck'))
        if t == TEMPERATURES[0] and text != INPUT.read_text():
            sys.exit('the generator no longer writes %s; run --input and look at the difference' % INPUT.name)
        status, log = job(out / ('run-%dK' % t), text)
        if 'ERROR' in log or not re.search(r'(?m)^quit', log):
            sys.exit('the run at %d K failed (status %d); the end of its log:\n%s' % (t, status, log[-2000:]))
        found.append((t, lattice(log)))
    text = summary(found) + 'Wall time: %.0f s\n' % (time.time() - start)
    (out / 'summary.txt').write_text(text)
    shutil.copy(str(HERE / 'about.txt'), str(out))
    print(text + 'The files are in %s' % out)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
