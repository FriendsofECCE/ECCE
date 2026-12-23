#!/usr/bin/env python3
"""A basis set for one atom reaches that atom only, in all three inputs (#1105).

Water, STO-3G on the first hydrogen (atom 2), 6-31G** on the second (atom 3).
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

PARSERS = Path(__file__).resolve().parents[2] / 'scripts' / 'parsers'
STO = '\n     3.42525091     0.15432897\n     0.62391373     0.53532814\n'
NUM = ('NumericalBasis\nbasis "ao basis" spherical print\nH    S' + STO +
       'H3    S\n     0.64012170     1.00000000\nH3    P\n     1.10000000     1.00000000\n'
       'O    S' + STO + 'END\nEndNumericalBasis\n')
NAMES = ('NameBasis\nbasis "ao basis" spherical print\nH library "STO-3G"\n'
         'H3 library "6-31G**"\nO library "6-31G"\nEND\nEndNameBasis\n')
FRAG = ('num_atoms: 3\n', 'atom_info: symbol cart\natom_list:\n'
        'O 0.0 0.0 0.117\nH 0.0 0.757 -0.469\n%s 0.0 -0.757 -0.469\n')
PARAM = ('title: w\nCategory: SCF\nTheory: RHF\nRunType: Energy\nCharge: 0\n'
         'ChemSys.Multiplicity: 1\nBasisSet.Coordinates: Spherical\n')
bad = 0


def check(ok, what, detail=''):
    global bad
    print('%s %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        bad += 1
        print(detail)


def translate(code, text):
    return subprocess.run([sys.executable, str(PARSERS / ('std2' + code))], input=text.encode(),
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def deck(code, generator, template, std, last='H'):
    made = translate(code, std)
    with tempfile.TemporaryDirectory() as tmp:
        top = Path(tmp)
        (top / 'w.basis').write_bytes(made.stdout)
        (top / 'w.frag').write_text('title: w\n' + FRAG[0] + FRAG[1] % last)
        (top / 'w.param').write_text(PARAM)
        shutil.copyfile(str(PARSERS / template), str(top / 'w.in'))
        run = subprocess.run([sys.executable, str(PARSERS / generator), '-n', 'w', '-t', 'w.in', '-pfbs'
                              if code == 'Gaussian-16' else '-pfb'],
                             cwd=tmp, env=dict(os.environ, ECCE_HOME=str(PARSERS.parents[1])), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return run.returncode, (top / 'w.in').read_text(), run.stdout.decode()


for kind, std in (('named', NAMES + NUM), ('explicit', NUM)):
    rc, text, log = deck('NWChem', 'ai.nwchem', 'nwch.tpl', std)
    atoms = re.findall(r'^ (\w+) +-?0\.0 ', text, re.M)
    check(rc == 0 and atoms == ['O', 'H', 'H3'] and re.search(r'^ *H3 +(library|S)', text, re.M),
          'NWChem %s: atom 3 has the tag of its set' % kind, text + log)
    rc, text, log = deck('Gaussian-16', 'ai.gauss16', 'g16.tpl', std)
    check(rc == 0 and re.findall(r'^ ([\w ]+) 0$', text, re.M) == ['2', '3', 'O '] and
          'NoSymm' in text, 'Gaussian 16 %s: centres by number, NoSymm' % kind, text + log)
    rc, text, log = deck('ORCA', 'ai.orca', 'orca.tpl', std)
    check(rc == 0 and re.search(r'^ H +0.0 +-0.757 +-0.469\n  NewGTO.*\bend\n', text, re.M | re.S) and
          len(re.findall('NewGTO', text)) == 3 and not re.search(r'NewGTO H3', text),
          'ORCA %s: the set follows the atom' % kind, text + log)
for code, generator, template in (('NWChem', 'ai.nwchem', 'nwch.tpl'),
                                  ('Gaussian-16', 'ai.gauss16', 'g16.tpl'),
                                  ('ORCA', 'ai.orca', 'orca.tpl')):
    rc, text, log = deck(code, generator, template, NAMES + NUM, 'F')
    check(rc != 0 and 'H3' in log, code + ': another element at that place is refused', log)
for code in ('GAMESS-UK', 'Gaussian-09', 'ECCEQM'):
    made = translate(code, NAMES + NUM)
    check(made.returncode != 0 and b'H3' in made.stderr, code + ' refuses a single-atom set', made.stderr)
sys.exit(1 if bad else 0)
