#!/usr/bin/env python3
"""ECCE-SE IRC length: with the default settings each direction runs until it
reaches a minimum, under a ceiling that grows with the molecule.  A fixed 20
points took the Claisen rearrangement of allyl vinyl ether only 2 bohr*sqrt(amu)
from its TS, far from both ends.

    irc_size_test.py ECCE-SE
"""
import math
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
ENDS = Path(__file__).resolve().parent / 'ts_ends'
EXE = os.path.abspath(sys.argv[1])
HARTREE_KCAL = 627.5095
failures = []


def check(ok, what, detail=''):
    if not ok:
        failures.append(what)
    print('ok  ' if ok else 'FAIL', what, '' if ok else detail)


def run(work, name, text):
    Path(work, name + '.sein').write_text(text)
    done = subprocess.run([EXE, name + '.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    out = done.stdout.decode().replace('\r\n', '\n')
    Path(work, name + '.seout').write_text(out)
    return done.returncode, out


def final_atoms(out):
    rows = re.findall(r'begin atoms\b[^\n]*\n(.*?)end atoms', out, re.S)[-1].split('\n')
    return [(r.split()[1], [float(x) for x in r.split()[3:6]]) for r in rows if r.strip()]


def geometry(atoms):
    return 'geometry\n' + ''.join('%s %.8f %.8f %.8f\n' % (s, *x) for s, x in atoms) + 'end\n'


def energy(out):
    return float(re.findall(r'^energy_total (\S+)', out, re.M)[-1])


with tempfile.TemporaryDirectory(prefix='eccese_irc_size_') as work:
    # The dialog's default (0: automatic) writes no ceiling into the input.
    Path(work, 'a.param').write_text('title:\tw\nCategory:\tSE\nTheory:\tGFN2-xTB\nRunType:\tIRC\nCharge:\t0\n'
                                     'ES.ChemSys.Multiplicity:\t1\nES.Runtype.IRC.MaximumStepsValue:\t0\n')
    Path(work, 'a.frag').write_text('title:\tw\ntype:\tmolecule\ncharge:\t0\nnum_atoms:\t3\natom_info:\tsymbol cart\n'
                                    'atom_list:\n O 0 0 0\n H 0.9 0 0.1\n H -0.2 0.95 0\n')
    Path(work, 'a.tpl').write_bytes((PARSERS / 'eccese.tpl').read_bytes())
    said = subprocess.run([sys.executable, str(PARSERS / 'ai.eccese'), '-p', '-f', '-n', 'a', '-t', 'a.tpl'], cwd=work,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout.decode()
    text = Path(work, 'a.tpl').read_text()
    check('\nruntype irc\n' in text and 'irc_max_points' not in text and '\nirc_step 0.1\n' in text,
          'automatic: no irc_max_points in the input', text + said)

    # The chair saddle from the chair-nearest ends, as in ts_test.py.
    block = lambda name, f: name + '\n' + '\n'.join((ENDS / f).read_text().splitlines()[2:]) + '\nend\n'
    head = 'runtype %s\ncharge 0\nmultiplicity 1\n'
    rc, out = run(work, 'ts', head % 'ts' + block('reactant', 'claisen-reactant-chair.xyz')
                  + block('product', 'claisen-product-chair.xyz'))
    ts = final_atoms(out)
    d_ts = math.dist(ts[0][1], ts[5][1])
    check(rc == 0 and 1.7 < d_ts < 2.4, 'Claisen TS: C1-C6 %.2f A' % d_ts, out[-400:])

    # The IRC with the default settings: no irc_max_points.
    rc, out = run(work, 'irc', head % 'irc' + geometry(ts))
    ends = dict(re.findall(r'^irc_end (forward|backward) (\S+)$', out, re.M))
    check(rc == 0 and ends == {'forward': 'minimum', 'backward': 'minimum'},
          'both directions end at a minimum: %s' % ends, out[-600:])
    paths = re.findall(r'begin irc_geometry[^\n]*\n(.*?)end irc_geometry', out, re.S)
    table = re.findall(r'begin irc_table[^\n]*\n(.*?)end irc_table', out, re.S)
    energies = [float(r.split()[2]) for r in table[-1].strip().split('\n')] if table else []
    if len(paths) < 3 or len(energies) != len(paths):
        check(False, 'IRC path read', out[-600:])
    else:
        sym = [r.split()[1] for r in paths[0].strip().split('\n')]
        tips = []
        for p, e in ((paths[0], energies[0]), (paths[-1], energies[-1])):
            xyz = [[float(v) for v in r.split()[2:5]] for r in p.strip().split('\n')]
            tips.append((math.dist(xyz[0], xyz[5]), math.dist(xyz[2], xyz[3]), e, list(zip(sym, xyz))))
        # The minima that optimisations from anywhere on either branch reach; the
        # soft torsional tail leading to them is optimised, not walked.
        tips.sort(key=lambda t: -t[0])   # the reactant end has C1 and C6 apart
        for (c16, o34, e, atoms), name, want in zip(tips, ('reactant', 'product'), ((5.03, 1.41), (1.53, 4.37))):
            check(abs(c16 - want[0]) < 0.1 and abs(o34 - want[1]) < 0.1,
                  '%s end: C1-C6 %.2f, O3-C4 %.2f A (expected %.2f, %.2f)' % (name, c16, o34, *want))
            rc, opt = run(work, 'opt_' + name, head % 'optimize' + geometry(atoms))
            gap = (e - energy(opt)) * HARTREE_KCAL if rc == 0 else float('inf')
            check(abs(gap) < 0.1, '%s end: %.2f kcal/mol above its optimised structure' % (name, gap), opt[-300:])
print('FAILED' if failures else 'all passed')
sys.exit(1 if failures else 0)
