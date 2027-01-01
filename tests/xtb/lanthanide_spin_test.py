#!/usr/bin/env python3
"""ECCE-SE with lanthanide aqua ions: the spin is that of all the electrons.

    lanthanide_spin_test.py ECCE-SE

GFN2 keeps the 4f shell of La-Lu in the core (three valence electrons), so the
core of Ce, Gd, ... holds an odd number of electrons. [Ce(H2O)8]3+ (4f1) and
[Gd(H2O)8]3+ (4f7) have an odd electron count: a doublet or an octet is valid
and a singlet is not; [La(H2O)8]3+ (4f0) is a singlet. The 4f electrons are
not in the model, so the Gd octet and doublet give the same energy.
"""
import math
import os
import re
import subprocess
import sys
import tempfile

failures = []


def check(ok, what, detail=''):
    if not ok:
        failures.append(what)
    print('ok  ' if ok else 'FAIL', what, '' if ok else detail)


def aqua(symbol, r=2.45):
    """Square antiprism of eight waters around the ion, hydrogens outward."""
    atoms = [(symbol, 0.0, 0.0, 0.0)]
    half = math.radians(52.25)
    for layer, theta in ((0, math.radians(57.0)), (1, math.radians(123.0))):
        for k in range(4):
            phi = math.radians(90.0 * k + 45.0 * layer)
            u = (math.sin(theta) * math.cos(phi), math.sin(theta) * math.sin(phi), math.cos(theta))
            v = (math.cos(theta) * math.cos(phi), math.cos(theta) * math.sin(phi), -math.sin(theta))
            o = tuple(r * c for c in u)
            atoms.append(('O',) + o)
            for s in (1, -1):
                atoms.append(('H',) + tuple(o[i] + 0.96 * (math.cos(half) * u[i] + s * math.sin(half) * v[i])
                                            for i in range(3)))
    return atoms


def run(exe, work, symbol, uhf, report=False):
    path = os.path.join(work, '%s.xyz' % symbol)
    atoms = aqua(symbol)
    with open(path, 'w') as f:
        f.write('%d\n[%s(H2O)8]3+\n' % (len(atoms), symbol))
        for a in atoms:
            f.write('%s %.6f %.6f %.6f\n' % a)
    args = [exe, path, '--chrg', '3', '--uhf', str(uhf)] + (['--ecce'] if report else [])
    done = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=work,
                          env=dict(os.environ, OMP_NUM_THREADS='2'), timeout=300)
    return done.returncode, done.stdout.decode(errors='replace')


def energy(text):
    m = re.search(r'^total energy\s+(-?\d+\.\d+) Eh', text, re.M)
    return float(m.group(1)) if m else None


def main():
    exe = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory() as work:
        rc, text = run(exe, work, 'La', 0)
        check(rc == 0 and energy(text) is not None, '[La(H2O)8]3+ singlet runs', text[-400:])
        rc, text = run(exe, work, 'La', 1)
        check(rc != 0 and 'do not fit' in text, '[La(H2O)8]3+ doublet is refused', text[-400:])

        rc, text = run(exe, work, 'Ce', 1)
        check(rc == 0 and energy(text) is not None, '[Ce(H2O)8]3+ doublet (4f1) runs', text[-400:])
        rc, text = run(exe, work, 'Ce', 0)
        check(rc != 0 and 'do not fit' in text, '[Ce(H2O)8]3+ singlet is refused', text[-400:])

        rc, octet = run(exe, work, 'Gd', 7)
        check(rc == 0 and energy(octet) is not None, '[Gd(H2O)8]3+ octet (4f7) runs', octet[-400:])
        rc, doublet = run(exe, work, 'Gd', 1)
        check(rc == 0 and energy(doublet) is not None, '[Gd(H2O)8]3+ doublet runs', doublet[-400:])
        if energy(octet) is not None and energy(doublet) is not None:
            check(abs(energy(octet) - energy(doublet)) < 1e-8,
                  'the 4f electrons are in the core: octet and doublet have one energy',
                  '%.10f / %.10f' % (energy(octet), energy(doublet)))
        rc, text = run(exe, work, 'Gd', 0)
        check(rc != 0 and 'do not fit' in text, '[Gd(H2O)8]3+ singlet is refused', text[-400:])
        rc, text = run(exe, work, 'Gd', 7, report=True)
        check(rc == 0 and re.search(r'^multiplicity 8$', text, re.M) is not None,
              'the report names the multiplicity given (8)', text[-400:])
    print('FAILED: ' + '; '.join(failures) if failures else 'PASSED')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
