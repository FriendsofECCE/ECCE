#!/usr/bin/env python3
"""A basis set for one atom reaches that atom only, in all three inputs (#1105),
and so does its core potential, or that it has none (#1490).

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


def deck(code, generator, template, std, last='H', frag=None):
    made = translate(code, std)
    with tempfile.TemporaryDirectory() as tmp:
        top = Path(tmp)
        (top / 'w.basis').write_bytes(made.stdout)
        (top / 'w.frag').write_text('title: w\n' + (frag or FRAG[0] + FRAG[1] % last))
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


def faults(code, text):
    """What the input check holds against a deck of two atoms."""
    with tempfile.TemporaryDirectory() as tmp:
        (Path(tmp) / 'deck').write_text(text)
        out = subprocess.run([sys.executable, str(PARSERS / 'verifyinput'), '-f', str(Path(tmp) / 'deck'),
                              '-c', code, '-a', '2'], stdout=subprocess.PIPE).stdout.decode()
    return [line for line in out.splitlines() if line.startswith('BAD')]


def bromine(sets, named, atoms=2):
    """Br atoms in a row; sets maps a centre to the core of its potential, or None."""
    def part(lines, title):
        return title + ''.join(lines) + 'END\n' if lines else ''
    ao = 'basis "ao basis" spherical print\n'
    text = ('NumericalBasis\n' + part(['%s    S%s' % (c, STO) for c in sets], ao) +
            part(['%s nelec %d\n%s ul\n2 1.0 -%d.5\n%s s\n2 2.0 3.5\n' % (c, n, c, n, c)
                  for c, n in sets.items() if n], 'ECP\n') + 'EndNumericalBasis\n')
    if named:
        text = ('NameBasis\n' + part(['%s library "%s"\n' % (c, 'LANL2DZ ECP' if n else '6-31G*')
                                      for c, n in sets.items()], ao) +
                part(['%s library "LANL2DZ ECP"\n' % c for c, n in sets.items() if n], 'ECP\n') +
                'EndNameBasis\n') + text
    frag = 'num_atoms: %d\natom_info: symbol cart\natom_list:\n' % atoms + ''.join(
        'Br 0.0 0.0 %.1f\n' % (2.3 * i) for i in range(atoms))
    return text, frag


WITHOUT = 'Atom Br2 (number 2 in the atom list) has a basis set without a core potential while other Br atoms have one'
WITH = 'Atom Br2 (number 2 in the atom list) has a basis set with a core potential while other Br atoms have none'
for named in (False, True):
    kind = 'named' if named else 'explicit'
    for sets, refusal, orca, gaussian in (
            ({'Br': 28, 'Br2': None}, WITHOUT, (['Br'], 1), [('1', '28')]),
            ({'Br': None, 'Br2': 28}, WITH, (['28'], 0), [('2', '28')]),
            ({'Br': 28, 'Br2': 18}, '', (['Br', '18'], 0), [('1', '28'), ('2', '18')]),
            ({'Br': 28}, '', (['Br'], 0), [('BR', '28')])):
        what = '%s %s' % (kind, sets)
        std, frag = bromine(sets, named)
        rc, text, log = deck('NWChem', 'ai.nwchem', 'nwch.tpl', std, frag=frag)
        check((rc != 0 and refusal in log) if refusal else rc == 0 and 'ECP\n' in text,
              'NWChem %s: %s' % (what, 'refused' if refusal else 'written'), text + log)
        rc, text, log = deck('ORCA', 'ai.orca', 'orca.tpl', std, frag=frag)
        check(rc == 0 and not faults('ORCA', text), 'ORCA %s: input check' % what, text)
        block, xyz = text.split('* xyz')
        check(rc == 0 and len(re.findall('NewECP Br$', block, re.M)) == ('Br' in orca[0]) and
              re.findall(r'N_core (\d+)', xyz) == [n for n in orca[0] if n != 'Br'] and
              len(re.findall(r'2\.3\n  DelECP\n  NewGTO', xyz)) == text.count('DelECP') == orca[1],
              'ORCA %s: potentials' % what, text + log)
        rc, text, log = deck('Gaussian-16', 'ai.gauss16', 'g16.tpl', std, frag=frag)
        check(rc == 0 and re.findall(r'^([\w ]+?) +0\nBR\d*-ECP +\d+ +(\d+)', text, re.M) ==
              gaussian, 'Gaussian 16 %s: potentials' % what, text + log)
    std, frag = bromine({'Br': 28, 'Br2': 18}, named)
    rc, text, log = deck('NWChem', 'ai.nwchem', 'nwch.tpl', std, frag=frag)
    check(rc == 0 and not faults('NWChem', text), 'NWChem %s: input check, two potentials' % kind, text)
    # The same input with the potential of one of the two atoms taken out.
    head, ecp = text.split('ECP\n', 1)
    for tag, refusal in (('Br2', WITHOUT), ('Br', WITH)):
        one = re.sub(r'^ *%s (library[^\n]*\n|nelec.*?(?=^Br2 nelec|^END))' % tag, '', ecp, count=1, flags=re.M | re.S)
        sets = head.replace('Br2 library "LANL2DZ ECP"', 'Br2 library "6-31G*"') if tag == 'Br2' else head
        found = faults('NWChem', sets + 'ECP\n' + one)
        check(one != ecp and len(found) == 1 and refusal.replace(' (number 2 in the atom list)', '') in found[0],
              'NWChem %s: input check, only one %s' % (kind, 'without' if tag == 'Br2' else 'with'), sets + one + str(found))
    # Its element's potential is left without an atom.
    std, frag = bromine({'Br': 28, 'Br1': None}, named, 1)
    rc, text, log = deck('NWChem', 'ai.nwchem', 'nwch.tpl', std, frag=frag)
    check(rc == 0 and 'ECP\n' not in text, 'NWChem %s: unused potential left out' % kind, text + log)
    rc, text, log = deck('Gaussian-16', 'ai.gauss16', 'g16.tpl', std, frag=frag)
    check(rc == 0 and 'ECP' not in text and 'Pseudo' not in text,
          'Gaussian 16 %s: unused potential left out' % kind, text + log)
sys.exit(1 if bad else 0)
