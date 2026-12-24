#!/usr/bin/env python3
"""ecce-gmxanalysis membrane, the analysis the MARTINI pack brings.

    analysis_test.py MDANALYSIS [--work DIR]

No gmx is used, except to compare with it where there is one: the topology is that of
ecce_pp.top.  data/dppc-32: 11 frames, 2 ns, of 32 DPPC, run for this test.  The other
systems are made here, with an area and a thickness known beforehand.
"""
import csv
import io
import json
import math
import os
import random
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
PARSERS = REPO / 'packs' / 'MARTINI' / 'parsers'
sys.path.insert(0, str(PARSERS))
import martini_membrane as mm      # noqa: E402

failed = 0


def check(ok, what, detail=''):
    global failed
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else ': %s' % (detail,)))
    failed += not ok
    return ok


def cli(env, calc, *args):
    r = subprocess.run([sys.executable, str(REPO / 'scripts' / 'ecce_gmxanalysis.py'), str(calc), *args],
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding='utf-8')
    return r.stdout, r.stderr


def ask(env, calc, *args):
    out, err = cli(env, calc, *args, '--json')
    return json.loads(out) if out.strip() else {'error': err}


def calculation(folder, top, trajectory):
    (folder / 'Outputs').mkdir(parents=True)
    (folder / 'Outputs' / 'ecce_pp.top').write_text(top)
    if isinstance(trajectory, Path):
        shutil.copy(trajectory, folder / 'Outputs' / 'traj.xtc')
    else:                                   # .gro text: the format is told from the content
        (folder / 'Outputs' / 'traj.xtc').write_text(trajectory)
    return folder


def made(kinds, frames):
    """Topology and .gro text of [(name, [(residue, atom)], copies)] with, for each frame,
    (box, z of every atom)."""
    top, names = '', []
    for name, atoms, copies in kinds:
        top += '[ moleculetype ]\n%s 3\n[ atoms ]\n' % name
        top += ''.join('%d T 1 %s %s 1 0.0\n' % (i + 1, res, atom) for i, (res, atom) in enumerate(atoms))
        names += atoms * copies
    top += '[ molecules ]\n' + ''.join('%s %d\n' % (name, copies) for name, _, copies in kinds)
    text = []
    for k, (box, heights) in enumerate(frames):
        text.append('made t= %.1f\n%d\n' % (1000.0 * k, len(names)))
        text += ['%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n' % (1, res, atom, (i + 1) % 100000, 1, 1, z % box[2])
                 for i, ((res, atom), z) in enumerate(zip(names, heights))]
        text.append('%10.5f%10.5f%10.5f\n' % box)
    return top, ''.join(text)


#  One phosphorus and 45 carbons: enough to be known as a lipid.
LIPID = [('POPC', 'N'), ('POPC', 'P31')] + [('POPC', 'C%d' % (i + 1)) for i in range(45)]
STEROL = [('CHL1', 'C%d' % (i + 1)) for i in range(27)] + [('CHL1', 'O3')]
WATER = [('SOL', 'OW'), ('SOL', 'HW1'), ('SOL', 'HW2')]
THICK, APART, HEIGHT = 3.6, 3.8, 10.0


def atomistic(shift, water=True):
    """12 lipids and 4 sterols in each leaflet, the phosphorus 1.9 nm from the middle,
    water evenly outside +-1.8 nm; the edge of the box grows from 2 to 2.9 nm in 10 frames."""
    counts = [('POPC', LIPID, 24), ('CHL1', STEROL, 8)] + ([('SOL', WATER, 1280)] if water else [])
    frames = []
    for k in range(10):
        z = []
        for i in range(24):
            side = 1 if i < 12 else -1
            z += [side * 2.1, side * APART / 2] + [side * 1.7 * c / 44 for c in range(45)]
        for i in range(8):
            z += [0.5 if i < 4 else -0.5] * 27 + [1.2 if i < 4 else -1.2]
        for i in range(1280 if water else 0):
            z += [THICK / 2 + (i + 0.5) * (HEIGHT - THICK) / 1280] * 3
        frames.append(((2 + 0.1 * k, 2 + 0.1 * k, HEIGHT), [v + shift for v in z]))
    return made(counts, frames)


def means(res):
    return {s['name']: s for s in res.get('summary', [])}


def main():
    program = os.path.abspath(sys.argv[1])
    base = sys.argv[sys.argv.index('--work') + 1] if '--work' in sys.argv else None
    with tempfile.TemporaryDirectory(prefix='membrane-', dir=base) as tmp:
        tmp = Path(tmp)
        pack = tmp / 'packs' / 'MARTINI'
        shutil.copytree(PARSERS, pack / 'parsers', ignore=shutil.ignore_patterns('__pycache__'))
        (pack / 'manifest.json').write_text('{"name": "MARTINI", "version": "1.0.0"}')
        env = dict(os.environ, ECCE_PACK_DIRS=str(tmp / 'packs'), ECCE_MDANALYSIS=program, ECCE_HOME=str(REPO))
        env.pop('ECCE_GROMACS', None)
        no_gmx = ('--gmx', str(tmp / 'none'))

        print('== coarse-grained, a run')
        top = (HERE / 'data' / 'dppc-32.top').read_text()
        calc = calculation(tmp / 'beads', top, HERE / 'data' / 'dppc-32.xtc')
        offered = ask(env, calc, 'groups', *no_gmx).get('offers')
        check(offered == [{'key': 'membrane', 'label': 'Membrane: area per lipid and thickness'}],
              'offered, without gmx', offered)
        res = ask(env, calc, 'membrane', *no_gmx)
        got, series = means(res), {s['name']: s['values'] for s in res.get('series', [])}
        if check(set(got) == {'area per lipid', 'thickness', 'distance between the phosphate groups'}, 'three curves', res):
            check(res['x']['unit'] == 'ns' and len(res['x']['values']) == 11 and abs(res['x']['values'][-1] - 2) < 1e-9,
                  '11 frames over 2 ns', res['x'])
            check(abs(res['begin'] - 2000 / 3) < 0.01, 'a third is left out of the averages unless told', res['begin'])
            check(0.45 < got['area per lipid']['average'] < 0.6 and 3.8 < got['thickness']['average'] < 5,
                  'values of a DPPC membrane', got)
            check([[s for s in p['series']] for p in res['plots']] == [[0], [1, 2]], 'area and thickness are two plots', res['plots'])
            all_ = means(ask(env, calc, 'membrane', '--begin', '0'))['area per lipid']
            values = series['area per lipid']
            check(abs(all_['average'] - sum(values) / 11) < 1e-9 and all_['error estimate'], '--begin 0 takes every frame', all_)
            late = means(ask(env, calc, 'membrane', '--begin', '1500'))['area per lipid']
            check(abs(late['average'] - sum(values[8:]) / 3) < 1e-9, '--begin 1500 the last three', late)
            check('error' in ask(env, calc, 'membrane', '--begin', '5000'), 'a start after the end is an error')
            rows = list(csv.reader(io.StringIO(cli(env, calc, 'membrane', '--csv')[0])))
            check(rows[0][:3] == ['time (ns)', 'area per lipid (nm²)', 'thickness (nm)'] and len(rows) == 12, '.csv', rows[:2])

        print('== all-atom, made')
        for shift, where in ((HEIGHT / 2, 'in the middle of the box'), (0.3, 'across its edge')):
            calc = calculation(tmp / ('atoms%g' % shift), *atomistic(shift))
            check(ask(env, calc, 'groups', *no_gmx).get('offers'), where + ': offered')
            res = ask(env, calc, 'membrane', '--begin', '0')
            got = means(res)
            want = [(2 + 0.1 * k) ** 2 / 16 for k in range(10)]
            area = res.get('series', [{'values': []}])[0]['values']
            check(len(area) == 10 and max(abs(a - b) for a, b in zip(area, want)) < 1e-5,
                  'area: that of the box over 12 lipids and 4 sterols', area)
            blocks = [(want[2 * b] + want[2 * b + 1]) / 2 for b in range(5)]
            mean = sum(want) / 10
            error = math.sqrt(sum((b - mean) ** 2 for b in blocks) / 4 / 5)
            check(abs(got['area per lipid']['error estimate'] - error) < 1e-5, 'its error, from five blocks', got)
            check(abs(got['distance between the phosphate groups']['average'] - APART) < 0.002, 'P to P', got)
            check(abs(got['thickness']['average'] - THICK) < 0.05, 'thickness from the water', got)
        calc = calculation(tmp / 'dry', *atomistic(5, water=False))
        got = means(ask(env, calc, 'membrane'))
        check('thickness' not in got and 'area per lipid' in got, 'no water: no thickness from it', got)

        print('== not a membrane')
        rnd = random.Random(1)
        for name, kinds in (('lipids all over the box', [('POPC', LIPID, 24), ('SOL', WATER, 300)]),
                            ('water', [('SOL', WATER, 300)]),
                            ('phosphate in water', [('PI', [('PI', n) for n in ('P', 'O1', 'O2', 'O3', 'O4')], 20), ('SOL', WATER, 300)])):
            heights = [z for _, atoms, copies in kinds for _ in range(copies) for z in [rnd.uniform(0, 10)] * len(atoms)]
            calc = calculation(tmp / name.replace(' ', '-'), *made(kinds, [((3, 3, 10), heights)]))
            said = ask(env, calc, 'groups', *no_gmx)
            check(said.get('offers') == [], name + ': not offered', said)

        gmx = shutil.which('gmx')
        if gmx:
            print('== against gmx')
            gro = tmp / 'frames.gro'
            #  Any structure with as many atoms does for trjconv; the names are those of the topology.
            names = [(res, atom) for name, copies in (('DPPC', 32), ('W', 480)) for _ in range(copies)
                     for res, atom in ([(w[3], w[4]) for w in (l.split() for l in top.split('[ molecules ]')[0].splitlines())
                                        if len(w) > 4 and w[3] == name])]
            (tmp / 'names.gro').write_text('names\n%d\n' % len(names) + ''.join(
                '%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n' % (1, r, a, i + 1, 0, 0, 0) for i, (r, a) in enumerate(names)) + ' 1 1 1\n')
            r = subprocess.run([gmx, 'trjconv', '-f', str(HERE / 'data' / 'dppc-32.xtc'), '-s', str(tmp / 'names.gro'), '-o', str(gro)],
                               input='0\n', text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if check(r.returncode == 0, 'gmx reads the frames', r.stdout[-500:]):
                with open(gro) as h:
                    rows = [mm.measure(box, beads) for _, box, beads in mm.frames(h)]
                worst = max(abs(row[key] - v) for name, key in (('area per lipid', 'area'), ('thickness', 'luzzati'))
                            for row, v in zip(rows, series[name]))
                check(len(rows) == 11 and worst < 1e-3, 'the same frame by frame', worst)
    print('%d failed' % failed)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
