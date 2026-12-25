#!/usr/bin/env python3
# SPDX-License-Identifier: ECL-2.0
"""ecce-se's optimisations and frequencies against stored ones of xtb 6.7.1.

    opt_hess_test.py ECCE-SE              the test
    opt_hess_test.py --make XTB           writes opt_hess_reference.json
"""
import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
STORED = os.path.join(HERE, 'opt_hess_reference.json')
NAMES = ('water', 'ammonia', 'formaldehyde')
ENERGY = 1e-6      # hartree; both optimisers stop within this of the minimum
FREQUENCY = 2.0    # 1/cm


def atoms(name):
    with open(os.path.join(HERE, 'molecules', name + '.xyz')) as f:
        return [line.split()[:4] for line in f.read().splitlines()[2:] if line.strip()]


def make(xtb):
    out = {}
    for name in NAMES:
        with tempfile.TemporaryDirectory() as work:
            text = subprocess.run([xtb, os.path.join(HERE, 'molecules', name + '.xyz'), '--ohess', 'vtight'],
                                  cwd=work, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=True).stdout.decode()
            with open(os.path.join(work, 'vibspectrum')) as f:
                rows = re.findall(r'^\s+\d+\s+a\s+(\S+)', f.read(), re.M)
        out[name] = {'energy': float(re.findall(r'TOTAL ENERGY\s+(\S+)', text)[-1]),
                     'frequencies': [float(x) for x in rows]}
    with open(STORED, 'w') as f:
        json.dump(out, f, indent=1)
        f.write('\n')


def run(program, name, runtype, extra=''):
    with tempfile.TemporaryDirectory() as work:
        deck = os.path.join(work, 'a.sein')
        with open(deck, 'w', newline='\n') as f:
            f.write('# test\nmethod GFN2-xTB\nruntype %s\n%sgeometry\n%s\nend\n' % (
                runtype, extra, '\n'.join(' '.join(a) for a in atoms(name))))
        done = subprocess.run([program, deck], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return done.returncode, done.stdout.decode().replace('\r\n', '\n')


def main():
    if sys.argv[1] == '--make':
        return make(sys.argv[2])
    failed = 0

    def check(ok, what):
        nonlocal failed
        failed += not ok
        print('ok  ' if ok else 'FAIL', what)

    with open(STORED) as f:
        stored = json.load(f)
    for name, want in stored.items():
        rc, text = run(sys.argv[1], name, 'optfreq', 'opt_conv tight\n')
        energy = float(re.findall(r'^energy_total (\S+)', text, re.M)[-1])
        block = re.search(r'^begin vibrations.*\n([\s\S]*?)^end vibrations', text, re.M).group(1)
        got = sorted(float(line.split()[1]) for line in block.splitlines())
        check(rc == 0 and text.endswith('end_of_output\n'), name + ' ends normally')
        check(abs(energy - want['energy']) < ENERGY, '%s energy, off by %.1e' % (name, energy - want['energy']))
        real, theirs = [x for x in got if abs(x) > 50], [x for x in sorted(want['frequencies']) if abs(x) > 50]
        worst = max(abs(a - b) for a, b in zip(real, theirs))
        check(len(real) == len(theirs) and worst < FREQUENCY, '%s: %d frequencies, worst %.2f' % (name, len(real), worst))
    rc, text = run(sys.argv[1], 'water', 'optimize', 'maxsteps 1\n')
    check(rc == 2 and 'not_converged geometry' in text, 'out of steps is said and gives status 2')
    # Soft torsions: 75 steps with the settings of ecce-qm.
    rc, text = run(sys.argv[1], 'trimethylphosphate', 'optimize')
    steps = int(re.search(r'^opt_evaluations (\d+)', text, re.M).group(1))
    check(rc == 0 and steps <= 60, 'trimethyl phosphate in %d steps' % steps)
    for extra, why in (('charge one\n', 'line 4 .*not a number'), ('basis x\n', 'line 4 .*not a keyword'),
                       ('multiplicity 2\n', 'do not fit')):
        rc, text = run(sys.argv[1], 'water', 'energy', extra)
        check(rc == 1 and re.search(why, text), extra.strip() + ' is refused')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
