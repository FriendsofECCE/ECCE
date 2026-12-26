#!/usr/bin/env python3
"""MD Analysis of runs stored without their trajectory file (#1183).

    tests/md/stored_frames_test.py [--program mdanalysis]

The class examples hold their frames in GEOMTRACE, LATTICEVEC and FRAMETIME.
g(r) from them must be that of the trajectory they came from, and what
help/src/ecce-md.md says of it. Without --program only what needs no
mdanalysis runs.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from ecce_input_test import Checker    # noqa: E402

check = Checker()
GAS = REPO / 'data/client/examples/genchem/gases-liquids-solids'
RUNS = REPO / 'src/md/examples'


def tool(program, folder, *args):
    env = dict(os.environ)
    if program:
        env['ECCE_MDANALYSIS'] = str(program)
    r = subprocess.run([sys.executable, str(REPO / 'scripts/ecce_gmxanalysis.py'), str(folder)] + list(args) +
                       ['--json'], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return json.loads(r.stdout.decode('utf-8'))


def example(name):
    return GAS / ('eccemd-' + name) / 'stored' / name


def rdf(program, folder, element):
    res = tool(program, folder, 'rdf', '--ref', 'element:' + element, '--sel', 'element:' + element)
    return res, [s.get('value') for s in res.get('summary', [])]


def props(folder, text):
    """A parser's records as stored properties."""
    steps, unit = {}, {}
    for key, rest in re.findall(r'^key: (\w+)\n(.*?)^END$', text, re.M | re.S):
        steps.setdefault(key, []).append(re.search(r'^values:\n(.*?)(?=^[a-z]+:|\Z)', rest, re.M | re.S).group(1))
        label = re.search(r'^rowlabels:\n(.*)$', rest, re.M)
        unit[key] = ' '.join(label.group(1).split()) if label else ''
    (folder / 'Props').mkdir(parents=True)
    for key, values in steps.items():
        with open(str(folder / 'Props' / key), 'w') as h:
            h.write('<tsvectable name="%s" rowLabels="%s">\n' % (key, unit[key]))
            for i, v in enumerate(values):
                h.write('  <step number="%d">%s</step>\n' % (i + 1, v.strip()))
            h.write('</tsvectable>\n')


def test_groups(program, top):
    res = tool(program, example('water_liquid'), 'groups')
    groups = res.get('groups', {})
    check(groups.get('elements') == [{'name': 'O', 'atoms': 216}, {'name': 'H', 'atoms': 432}] and
          groups.get('molecules') == [{'name': 'H2O', 'atoms': 648}], 'water: elements and molecules', str(res)[:400])
    check(any('From the 6 stored frames' in n for n in res['notes']), 'water: the notes say what was read', str(res['notes']))
    res = tool(program, example('argon_liquid'), 'energy', '--terms', 'Temperature')
    check(res.get('summary') and abs(res['summary'][0]['average'] - 90) < 3, 'argon: energies of an imported run', str(res)[:300])


def test_nothing(program, top):
    empty = top / 'empty'
    empty.mkdir()
    said = tool(program, empty, 'groups').get('error', '')
    check('nothing to analyse' in said and 'ecce-fetch' in said, 'no frames: why, and what to do', said)
    one = top / 'nobox'
    shutil.copytree(str(example('argon_liquid')), str(one))
    (one / 'Props' / 'LATTICEVEC').unlink()
    said = tool(program, one, 'groups').get('error', '')
    check('Only the energies can be analysed' in said, 'frames without a box are not used', said)
    slab = top / 'slab'
    shutil.copytree(str(example('argon_liquid')), str(slab))
    (slab / 'Outputs' / 'argon_liquid.mdout').unlink()
    (slab / 'Outputs' / 'prod.mdp').write_text('pbc = xy\n')
    check('error' in tool(program, slab, 'groups'), 'a run not periodic in z is not used')


def test_examples(program, top):
    # Peak height, its place in nm, neighbours to the first minimum: the table of
    # the help page, within the scatter of the few frames an example has.
    for name, element, height, place, near in (
            ('argon_liquid', 'Ar', (2.6, 3.1), (0.36, 0.38), (11.3, 12.8)),
            ('argon_solid', 'Ar', (5, 8), (0.36, 0.385), (11.9, 12.1)),
            ('water_liquid', 'O', (2.7, 3.5), (0.27, 0.285), (4, 5.5))):
        res, got = rdf(program, example(name), element)
        ok = len(got) == 4 and all(lo <= v <= hi for v, (lo, hi) in
                                   zip((got[0], got[1], got[3]), (place, height, near)))
        check(ok, name + ': first peak and neighbours', '%s %s' % (got, res.get('error')))
        run = top / name
        run.mkdir()
        source = RUNS / name.replace('_', '-')
        for f in (source / 'eccemd.mdin', source / 'results/eccemd.gro', source / 'results/eccemd.mdout'):
            shutil.copy(str(f), str(run))
        full, _ = rdf(program, run, element)
        a, b = (r['series'][0]['values'] if r.get('series') else [] for r in (res, full))
        # A distance on the edge of a bin may round into the next one.
        close = a and abs(len(a) - len(b)) <= 1 and sum(abs(x - y) for x, y in zip(a, b)) < 0.005 * sum(b)
        check(close, name + ': g(r) is that of the trajectory', '%d %d' % (len(a), len(b)))
    res = tool(program, example('water_liquid'), 'density', '--group', 'all', '--dens', 'mass')
    check(res.get('summary') and abs(res['summary'][0]['value'] - 1000) < 20, 'water: mass density', str(res)[:300])


def test_other_codes(program, top):
    traj = GAS / 'gromacs-ar-liquid/1-dynamics/ecce-parse-traj.txt'
    with open(str(traj)) as h:
        text = subprocess.run([sys.executable, str(REPO / 'scripts/parsers/gromacs.geomtrace')], stdin=h,
                              stdout=subprocess.PIPE, universal_newlines=True).stdout
    run = top / 'gromacs'
    props(run, text)
    res, got = rdf(program, run, 'Ar')
    check(len(got) == 4 and 0.36 <= got[0] <= 0.39 and 2.4 <= got[1] <= 3.4 and 11 <= got[3] <= 13.5,
          'GROMACS argon: first peak and neighbours', '%s %s' % (got, res.get('error')))
    check(any('traj.xtc' in n for n in res['notes']), 'GROMACS: the missing file is named')
    res = tool(program, run, 'groups', '--gmx', str(top / 'no-gmx'))
    check('Ar' in str(res.get('groups')) and not res.get('needs_gmx'),
          'GROMACS: a computer without gmx offers the analyses of the stored frames',
          '%s %s' % (res.get('needs_gmx'), res.get('error')))
    run = top / 'lammps'
    shutil.copytree(str(example('argon_liquid')), str(run))
    (run / 'Outputs' / 'argon_liquid.mdout').unlink()
    (run / 'Outputs' / 'lammps.lmpout').write_text('LAMMPS\n')
    res, got = rdf(program, run, 'Ar')
    check(len(got) == 4 and any('lammps.lammpstrj' in n for n in res['notes']), 'LAMMPS: the stored frames are used',
          '%s %s' % (got, res.get('error')))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--program', type=Path)
    a = ap.parse_args()
    program = a.program.resolve() if a.program else None
    with tempfile.TemporaryDirectory() as t:
        for part in (test_groups, test_nothing) + ((test_examples, test_other_codes) if program else ()):
            part(program, Path(t))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
