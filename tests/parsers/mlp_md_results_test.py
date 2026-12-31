#!/usr/bin/env python3
"""An MLP (MACE) Molecular Dynamics output stores the series ECCE-MD stores.

The MD Summary panel (KeyValuePropertyPanel) and the MD plots (results.h5
series) read TEVEC as the total energy, MDPEVEC, MDKEVEC, TEMPVEC at TIMEVEC,
and the code's own MDTEMPAVG; MD Summary shows a dynamics run only when
MDKEVEC is there.  This replays real ecce-mlp-driver outputs through
mlp.desc, as eccejobmonitor does, runs the parse scripts, and checks every
series against the output's own "MD step" lines.  An optimisation must keep
its TEVEC (one per step, the energy) and get no MD series.
"""
import os
import re
import subprocess
import sys
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from eccejobmonitor_sim import read_desc, replay, run_parser, parse_parser_output  # noqa: E402

SCRIPTS = os.path.join(REPO, 'scripts', 'parsers')
EV = 27.211386245988
NUM = r'(-?\d+\.\d+(?:[eE][-+]?\d+)?)'
STEP = re.compile(r'^MD step\s+\d+\s+time\s+(\d+\.\d+) ps\s+Epot\s+' + NUM + r' eV\s+Ekin\s+' +
                  NUM + r' eV\s+T\s+' + NUM + r' K.*\sEtot\s+' + NUM + r' Eh', re.M)
fails = 0


def check(ok, what):
    global fails
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    fails += not ok


def stored(path, runtype):
    """key -> list of (values, units), in the order the job store gets them."""
    desc = read_desc(os.path.join(SCRIPTS, 'mlp.desc'))
    result = replay(desc, path)
    keys = defaultdict(list)
    for entry in desc.live_entries():
        for block in result.delivered_for(entry):
            out, err, rc = run_parser(SCRIPTS, entry, block,
                                      ('.', runtype, 'SE', 'MACE', '0'))
            if rc != 0:
                check(False, '%s exits 0: %s' % (entry.script, err.strip()))
            for rec in parse_parser_output(out):
                try:
                    values = [float(v) for v in rec['flat'].get('values', '').split()]
                except ValueError:      # VERSION: words
                    values = []
                keys[rec['key']].append((values, rec['flat'].get('units', '')))
    return keys


def series(keys, key):
    return [v[0][0] for v in keys.get(key, []) if v[0]]


def close(a, b, tol):
    return len(a) == len(b) and all(abs(x - y) <= tol for x, y in zip(a, b))


def md(path, label):
    print('--- %s' % label)
    text = open(path, encoding='utf-8', errors='replace').read()
    rows = [tuple(float(g) for g in m.groups()) for m in STEP.finditer(text)]
    mean = float(re.search(r'^MD finished:.*mean temperature (\S+) K', text, re.M).group(1))
    keys = stored(path, 'MD')
    n = len(keys.get('GEOMTRACE', []))
    check(n == len(rows) and n > 1, '%d frames, one MD step line each (%d)' % (n, len(rows)))
    for key in ('TEVEC', 'MDPEVEC', 'MDKEVEC', 'TEMPVEC', 'TIMEVEC'):
        check(len(series(keys, key)) == n, '%s: one value per frame (%d of %d)'
              % (key, len(series(keys, key)), n))
    check(close(series(keys, 'TIMEVEC'), [r[0] for r in rows], 1e-6), 'TIMEVEC is the step time')
    check(close(series(keys, 'MDPEVEC'), [r[1] / EV for r in rows], 1e-9),
          'MDPEVEC is Epot in Hartree')
    check(close(series(keys, 'MDKEVEC'), [r[2] / EV for r in rows], 1e-9),
          'MDKEVEC is Ekin in Hartree')
    check(close(series(keys, 'TEMPVEC'), [r[3] for r in rows], 1e-9), 'TEMPVEC is T in K')
    check(close(series(keys, 'TEVEC'), [r[4] for r in rows], 1e-7),
          'TEVEC is the total energy (Etot Eh), not the potential: %r' % series(keys, 'TEVEC')[:2])
    for key, unit in (('TEVEC', 'Hartree'), ('MDPEVEC', 'Hartree'), ('MDKEVEC', 'Hartree'),
                      ('TEMPVEC', 'Kelvin')):
        units = set(v[1] for v in keys.get(key, []))
        check(units == {unit}, '%s in %s: %r' % (key, unit, units))
    avg = keys.get('MDTEMPAVG', [])
    check(len(avg) == 1 and close(avg[0][0], [mean], 1e-9) and avg[0][1] == 'Kelvin',
          'MDTEMPAVG is the driver\'s mean temperature %g K: %r' % (mean, avg))


def batch(path):
    # Batch=yes: many step lines in one input give what each gives alone.
    lines = [l for l in open(path, encoding='utf-8', errors='replace') if l.startswith('MD step')]
    script = os.path.join(SCRIPTS, 'mlp.mdstep')
    if not os.path.exists(script):
        check(False, 'mlp.mdstep exists')
        return

    def run(data):
        return subprocess.run([sys.executable, script, '.', 'MD'], input=data.encode('utf-8'),
                              capture_output=True).stdout
    single = b''.join(run(l) for l in lines)
    check(single and single == run(''.join(lines)), 'a batch of %d step lines = one by one'
          % len(lines))


def optimisation(path):
    print('--- optimisation: %s' % os.path.basename(path))
    keys = stored(path, 'Geometry')
    n = len(keys.get('GEOMTRACE', []))
    frames = [float(m) for m in re.findall(r'^energy:\s*(\S+)', open(path, errors='replace').read(), re.M)]
    check(n > 1 and close(series(keys, 'TEVEC'), [e / EV for e in frames[:n]], 1e-9),
          'TEVEC is the energy of each of the %d steps' % n)
    for key in ('MDKEVEC', 'MDPEVEC', 'TEMPVEC', 'MDTEMPAVG'):
        check(key not in keys, 'no %s' % key)


md(os.path.join(HERE, '..', 'progress', 'fixtures', 'mlp', 'water_md.mlpout'),
   'water, NVT, MACE medium-mpa-0')
md(os.path.join(HERE, 'fixtures', 'crest_mlp', 'mlp_md.out'), 'NaCl cell, NVE, Lennard-Jones')
batch(os.path.join(HERE, '..', 'progress', 'fixtures', 'mlp', 'water_md.mlpout'))
optimisation(os.path.join(HERE, '..', 'progress', 'fixtures', 'mlp', 'water_opt.mlpout'))
print('%d failure(s)' % fails)
sys.exit(1 if fails else 0)
