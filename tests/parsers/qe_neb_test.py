#!/usr/bin/env python3
"""Quantum ESPRESSO NEB (#182): the neb.x input against a stored one, the
checks of the two ends, and the parser against a neb.x 6.7 run (H + H2)."""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PARSERS = os.path.join(REPO, 'scripts', 'parsers')
FIXTURE = os.path.join(HERE, 'fixtures', 'qe', 'h3_neb')
STORED = os.path.join(HERE, 'expected', 'qe-neb.txt')
sys.path.insert(0, PARSERS)
from qe_path import nearest   # noqa: E402

FRAG = """fragment
title: h3
lattice_vectors:
6.5 0 0
0 5 0
0 0 5
num_atoms: 3
atom_info: symbol cart
atom_list:
H 0 0 0
H 1.6 0 0
H 2.35 0 0
"""
PARAM = """RunType: %s
title: h3
Charge: 0
ES.Theory.PW.PseudoDir: .
ES.Theory.PW.EcutWfc: 20
ES.Theory.PW.UseEcutRho: 1
ES.Theory.PW.EcutRho: 160
ES.Theory.PW.KPointScheme: Gamma point only
ES.Theory.PW.Occupations: Smearing
"""
PRODUCT = '3\nproduct%s\nH 0 0 0\nH 0.75 0 0\nH %s 0 0\n'
failed = []


def check(name, good, detail=''):
    print('  %s %s%s' % ('ok  ' if good else 'FAIL', name, '' if good else ' ' + str(detail)[-400:]))
    if not good:
        failed.append(name)


def deck(product, run='Transition State (NEB-CI)', more=''):
    with tempfile.TemporaryDirectory() as d:
        files = {'x.frag': FRAG, 'x.param': PARAM % run + more, 'H.pbe-rrkjus.UPF': '<UPF functional="PBE"/>\n'}
        if product:
            files['neb_product.xyz'] = product
        for name, text in files.items():
            with open(os.path.join(d, name), 'w') as f:
                f.write(text)
        shutil.copy(os.path.join(PARSERS, 'qe.tpl'), os.path.join(d, 'deck.tpl'))
        p = subprocess.run([sys.executable, os.path.join(PARSERS, 'ai.qe'), '-p', '-f', '-n', 'x', '-t', 'deck.tpl'],
                           cwd=d, capture_output=True, text=True, env=dict(os.environ, ECCE_HOME=REPO))
        try:
            with open(os.path.join(d, 'deck.tpl')) as f:
                text = f.read()
        except OSError:
            text = ''
        return p.returncode, re.sub(r"(pseudo_dir = )'.*'", r"\1'PSEUDO'", text), p.stderr + p.stdout


rc, text, err = deck(PRODUCT % ('', '2.35'))
if '--update' in sys.argv:
    with open(STORED, 'w') as f:
        f.write(text)
check('the input is the stored one', rc == 0 and text == open(STORED).read(), err[-400:])
check('no boundary message', 'boundary' not in err, err)
check('NEB has no climbing image', "CI_scheme = 'no-CI'" in deck(PRODUCT % ('', '2.35'), 'Transition State (NEB)')[1])
check('ends from another level are optimised',
      'first_last_opt = .true.' in deck(PRODUCT % ('', '2.35'), more='ES.Runtype.NEB.LevelsDiffer: true\n')[1])
wrapped = deck(PRODUCT % ('', '-4.15'))
check('an atom across the boundary takes the shortest way', wrapped[1] == text, wrapped[2])
check('and the message names it', 'atom 3 taken through the cell boundary' in wrapped[2], wrapped[2])
for name, product, words in (
        ('no product', '', 'pick the product'),
        ('another cell', PRODUCT % (' Lattice="7 0 0 0 5 0 0 0 5"', '2.35'), 'unit cell'),
        ('another number of atoms', '2\n\nH 0 0 0\nH 1 0 0\n', 'has 2 atoms'),
        ('another element', '3\n\nH 0 0 0\nO 0.75 0 0\nH 2.35 0 0\n', 'atom 2'),
        ('the same structure', '3\n\nH 0 0 0\nH 1.6 0 0\nH 2.35 0 0\n', 'same structure')):
    rc, _, err = deck(product)
    check('refused: ' + name, rc != 0 and words in err, (rc, err))
position, moved = nearest([[4, 0, 0], [3.6, 1.5, 0], [0, 0, 9]], (0, 0, 0), (3.6, 1.5, 0))
check('skew cell', moved and max(map(abs, position)) < 1e-9, position)


def parse(change=lambda t: t):
    with open(os.path.join(FIXTURE, 'qe.pwout')) as f:
        text = change(f.read())
    p = subprocess.run([sys.executable, os.path.join(PARSERS, 'qe.nebpath')], input=text, cwd=FIXTURE, capture_output=True, text=True)
    return p.stdout, p.stderr, text


out, err, text = parse()
energy = [float(v) for v in re.search(r'IRCENERGY\nsize: \n5\nvalues: \n(.*?)\nunits:\nHartree', out, re.S)[1].split()]
said = [float(v) for v in re.findall(r'activation energy \(..\) =\s+(\S+) eV', text)[-2:]]
check('five images, five structures', out.count('key: IRCGEOM') == 5 and not err, err)
check('barrier forward and back as neb.x prints them',
      all(abs((max(energy) - e) * 27.211386 - s) < 2e-5 for e, s in zip((energy[0], energy[-1]), said)), (energy, said))
check('the first structure in Angstrom', ' 1.60000000 0.00000000 0.00000000' in out)
check('an unconverged path is named', 'not converged' in parse(lambda t: t.replace('neb: convergence achieved', ''))[1])
check('a pw.x output gives no path', parse(lambda t: t.replace('Program NEB', 'Program PWSCF'))[0] == '')
print('FAILED' if failed else 'PASSED')
sys.exit(bool(failed))
