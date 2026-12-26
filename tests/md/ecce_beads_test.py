#!/usr/bin/env python3
"""ECCE-MD's beads as ECCE runs them (#1519).

    tests/md/ecce_beads_test.py [--program ecce-md] [--analysis mdanalysis] [--update]

The input of both models (equal to ecce_golden/beads-<case>.mdin; --update
rewrites them), what is refused, the structure made at launch, and
the readers: the rows and the frames keep reduced units under keys of their own.
MD Analysis reads such a run in reduced units, chains longer than half the box included.
"""
import argparse
import json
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
import ecce_input_test as inputs                    # noqa: E402
from ecce_input_test import PARSERS, WATER, Checker, verify    # noqa: E402
from ecce_results_test import geomtrace             # noqa: E402

check = Checker()
inputs.check = check
KEYS = ('Chains', 'ChainLength', 'BeadDensity', 'Lipids', 'LipidBoxEdge', 'LipidBoxHeight', 'LipidStart')
ROW = ('       400       2.0000       1.1000     -400.000000       50.000000     -350.000000      '
       '580.000000         0.000000         5.4533     4049.665142      3248.979544')
BEADS = '     0.850000      200'


def deck(folder, theory, runtype='Molecular Dynamics', **settings):
    folder.mkdir(parents=True)
    text = 'title: test\nCategory: FF\nTheory: %s\nRunType: %s\nCharge: 0\n' % (theory, runtype)
    for key, value in settings.items():
        text += 'ES.%s.ECCEMD.%s: %s\n' % ('Theory' if key in KEYS else 'Runtype', key, value)
    (folder / 'x.param').write_text(text)
    (folder / 'x.frag').write_text(inputs.frag(WATER, None))
    (folder / 'eccemd.mdin').write_bytes((PARSERS / 'eccemd.tpl').read_bytes())
    done = subprocess.run([sys.executable, str(PARSERS / 'ai.eccemd'), '-p', '-f', '-n', 'x', '-t', 'eccemd.mdin'],
                          cwd=str(folder), stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    return (None if done.returncode else (folder / 'eccemd.mdin').read_text()), done.stderr


def made(folder):
    (folder / 'launch.param').write_text('inputFile: eccemd.mdin\n')
    subprocess.run([sys.executable, str(PARSERS / 'eccemd.launchpp'), '-p', 'launch.param'], cwd=str(folder), check=True)
    return (folder / 'ecce-structure.mvm').read_text()


def thermo(row):
    out = subprocess.run([sys.executable, str(PARSERS / 'eccemd.thermo')], input=row + '\n', stdout=subprocess.PIPE,
                         universal_newlines=True, check=True).stdout
    return {k: float(v) for k, v in re.findall(r'key: (\S+)\nsize:\n1\nvalues:\n(\S+)', out)}, out


def centres(gro, length):
    """(time, centres of the chains) of each frame, unwrapped by the image counts."""
    lines, at = gro.splitlines(), 0
    while at < len(lines):
        count, time = int(lines[at + 1]), float(lines[at].split('t=')[1])
        box = [float(w) for w in lines[at + 2 + count].split()]
        sites = [([float(l[20 + 9 * k:29 + 9 * k]) for k in range(3)], [int(w) for w in l.split()[-3:]])
                 for l in lines[at + 2:at + 2 + count]]
        path = [[x + n * b for x, n, b in zip(r, image, box)] for r, image in sites]
        yield time, [[sum(c) / length for c in zip(*path[m:m + length])] for m in range(0, count, length)]
        at += count + 3


def analysed(folder, program, analysis, *options):
    script = HERE.parent.parent / 'scripts' / 'ecce_gmxanalysis.py'
    done = subprocess.run([sys.executable, str(script), str(folder), analysis, '--json'] + list(options),
                          env=dict(os.environ, ECCE_MDANALYSIS=program), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return json.loads(done.stdout.decode('utf-8') or '{}'), done.stderr.decode('utf-8')


def analysis_of_a_melt(work, ecce_md, program):
    """Chains of 30 in a box of 5.2 sigma: many are longer than half of it."""
    folder = work / 'long'
    text, err = deck(folder, 'KremerGrest', Chains=4, ChainLength=30, Steps=5000, FrameEvery=100)
    with open(str(folder / 'eccemd.mdout'), 'w') as out:
        subprocess.run([ecce_md, 'eccemd.mdin'], cwd=str(folder), stdout=out, check=True)

    def said(name):
        done = subprocess.run([program, '--eccemd', name, '--traj', 'eccemd.gro', '--out', 'p.txt'], cwd=str(folder),
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        return done.stdout
    out = said('eccemd.mdin')
    check('sigma2/tau (reduced)' in out and 'msd polymer 4 ' in out and not (folder / 'p.txt').exists() and
          not re.search(r'm/s| nm| ps| K\b', out), 'MD Analysis: speeds and displacements in reduced units', out)
    # The same run without its mark has records with the values.
    (folder / 'plain.mdin').write_text(text.replace('# ecce-beads', '#'))
    said('plain.mdin')
    fields = re.search(r'^ECCE-MDMSD [^;]*;4;([^;]*);([^;\n]*)', (folder / 'p.txt').read_text(), re.M)
    frames = [f for f in centres((folder / 'eccemd.gro').read_text(), 30) if f[0] >= 5 - 1e-6]
    for lag, value in list(zip(*[[float(w) for w in g.split(',')] for g in fields.groups()]))[:5]:
        step = round(lag / (frames[1][0] - frames[0][0]))
        moved = [math.dist(a, b) ** 2 for f, g in zip(frames, frames[step:]) for a, b in zip(f[1], g[1])]
        right = sum(moved) / len(moved)
        check(abs(value - right) < 1e-3 * right, 'MD Analysis: displacement of long chains after %g' % lag, (value, right))
    res, err = analysed(folder, program, 'groups')
    check(res.get('units') == dict(length='\u03c3', time='\u03c4'), 'MD Analysis: the units of the panel', err)
    res, err = analysed(folder, program, 'rdf', '--ref', 'element:X', '--sel', 'element:X', '--rmax', '2')
    peak = res['summary'][0] if res.get('summary') else {}
    check(peak.get('unit') == '\u03c3' and 0.9 < peak['value'] < 1.05, 'MD Analysis: g(r) peaks at a bond, in sigma', (peak, err))
    res, err = analysed(folder, program, 'energy', '--terms', 'Potential,Density')
    rows = [r.split() for r in (folder / 'eccemd.mdout').read_text().splitlines() if re.match(r'\s*\d+\s+\d+\.\d{4}\s', r)]
    series = res.get('series') or [{}, {}]
    check(series[0].get('unit') == '\u03b5' and abs(series[0]['values'][-1] - float(rows[-1][3]) / 120) < 1e-6 and
          set(series[1]['values']) == {0.85} and res['x']['unit'] == '\u03c4', 'MD Analysis: energies per bead', err)


def patterns():
    """(keys or curve, pattern) of each entry of eccemd.desc."""
    for part in (PARSERS / 'eccemd.desc').read_text().split('[END]'):
        begin = re.search(r'^Begin=(.*)$', part, re.M)
        yield part, begin.group(1) if begin else '$^'


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--program')
    parser.add_argument('--analysis')
    parser.add_argument('--update', action='store_true')
    options = parser.parse_args()
    program = options.program and shutil.which(options.program)
    work = Path(tempfile.mkdtemp(prefix='eccemd-beads-'))
    try:
        cases = {'melt': ('KremerGrest', dict(Chains=20, ChainLength=10), 20, 10),
                 'random': ('CookeLipid', dict(Lipids=80, LipidBoxEdge=8, LipidBoxHeight=12), 80, 3),
                 'bilayer': ('CookeLipid', dict(Lipids=163, LipidStart='ready bilayer'), 163, 3)}
        for name, (theory, settings, count, length) in cases.items():
            text, err = deck(work / name, theory, Steps=1000, FrameEvery=200, **settings)
            check(text is not None, name + ': the input is written', err)
            if text is None:
                continue
            golden = HERE / 'ecce_golden' / ('beads-%s.mdin' % name)
            if options.update:
                golden.write_text(text)
            check(golden.exists() and golden.read_text() == text, name + ': the input is the stored one')
            check(text.index('\nmodel ') < text.index('\nruntype md'), name + ': the model sets the units first')
            check('steps 800\n' in text and 'equilibration_steps 200\n' in text, name + ': the first fifth is not averaged')
            code, said = verify(work / name, text)
            check(code == 0, name + ': the Input Checker accepts it', said)
            mvm = made(work / name)
            check('length_unit: sigma\n' in mvm and 'num_atoms: %d\n' % (count * length) in mvm and
                  'num_bonds: %d\n' % (count * (length - 1)) in mvm, name + ': the beads and bonds of the structure')
            kinds = mvm.split('bead_list:\n')[1].split()
            check(kinds == (['1', '2', '2'] * count if length == 3 else ['1'] * count * length), name + ': types of the beads')
            if program:
                done = subprocess.run([program, 'eccemd.mdin'], cwd=str(work / name), stdout=subprocess.PIPE,
                                      stderr=subprocess.STDOUT, universal_newlines=True)
                check(done.returncode == 0, name + ': ecce-md runs it', done.stdout[-400:])
                rows = [r for r in done.stdout.splitlines() if re.match(r'\s*\d+\s+\d+\.\d{4}\s', r)]
                check(len(rows) > 5 and all(r.split()[-1] == str(count * length) for r in rows), name + ': rows end with the beads')
                frames, err = geomtrace(text + '\nECCE-TRAJ\n' + (work / name / 'eccemd.gro').read_text())
                trace, cells = frames.get('BEADTRACE', []), frames.get('LATTICEVEC', [])
                check(len(trace) == 6 and len(cells) == 6 and 'GEOMTRACE' not in frames, name + ': frames of beads', err)
                bonds = [math.dist(f[i], f[i + 1]) for f, _ in trace for i in range(count * length - 1) if (i + 1) % length]
                check(bool(bonds) and 0.8 < min(bonds) and max(bonds) < 1.5, name + ': chains are whole, in sigma')
                box = float(mvm.split('lattice_vectors:\n')[1].split()[0])
                check(bool(cells) and abs(cells[0][0][0][0] - box) < 1e-3, name + ': the box of the structure and the frames')
        for what, theory, settings in (('lipids too close', 'CookeLipid', dict(LipidStart='ready bilayer', LipidBoxEdge=7)),
                                       ('box too small', 'KremerGrest', dict(Chains=1, ChainLength=10)),
                                       ('no minimisation', 'KremerGrest', dict(runtype='Geometry'))):
            text, err = deck(work / what, theory, **settings)
            check(text is None and err.strip(), what + ' is refused', err)
        if program and options.analysis:
            analysis_of_a_melt(work, program, options.analysis)
        values, out = thermo(ROW + BEADS)
        check(values == dict(LJTEVEC=-1.75, LJPEVEC=-2.0, LJTEMPVEC=1.1, LJPRESSVEC=5.4533, LJDENSVEC=0.85) and
              'units' not in out,
              'a row of beads: energies per bead, no physical unit', out)
        check('TEMPVEC' in thermo(ROW)[0] and 'LJTEVEC' not in thermo(ROW)[0], 'a row of atoms is read as before')
        for part, begin in patterns():
            hit, atoms = bool(re.search(begin, ROW + BEADS)), bool(re.search(begin, ROW))
            if '[LJTEVEC]' in part:
                check(hit and not atoms, 'eccemd.desc: rows of beads go to the reduced keys')
            elif '[TEMPVEC]' in part or 'Progress=gmx-' in part and atoms:
                check(atoms and not hit, 'eccemd.desc: %s takes no beads' % begin[:30])
    finally:
        shutil.rmtree(str(work))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
