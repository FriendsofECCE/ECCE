#!/usr/bin/env python3
"""What each code does with the Builder's constraints, as its .edml says it:
the same answers as when the C++ knew the codes by name (#1483).

usage: constraint_use_test.py [constraint_use_test binary]
Without a binary it is compiled here (one small file, no libraries).
"""
import os
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CAP = os.path.join(ROOT, 'data', 'client', 'cap')

TAKES = {'ECCE-QM', 'GAMESS-UK', 'Gaussian-03', 'Gaussian-09', 'Gaussian-16',
         'Gaussian-98', 'MetaDyn', 'NWChem', 'ORCA'}
# Codes whose answer is meant to differ from the old rule: run types, kinds
# left out.
# fixed atoms never reached the GAMESS-UK input
NEW = {'LAMMPS': (('Geometry', 'Molecular Dynamics'), 'bond, angle, torsion'),
       'GAMESS-UK': (('Geometry', 'GeoVib'), 'fixed')}
# Codes newer than the old rule, with the reasons they give; ai.eccese writes
# the held coordinates for a Geometry run only.
LATER = {'ECCE-SE': {
    'GeoVib': 'not used by a GeoVib run (frequencies need an unconstrained minimum)',
    'Transition State*': 'not used by a transition-state search',
    'IRC': 'not used by an IRC'}}


def later_answer(code, runtype):
    for pattern, reason in LATER[code].items():
        if runtype == pattern or (pattern.endswith('*') and runtype.startswith(pattern[:-1])):
            return reason
    return 'used' if runtype == 'Geometry' else not_used_text(runtype)


def not_used_text(runtype):
    return 'not used by %s %s run' % ('an' if runtype[0] in 'AEIOUaeiou' else 'a',
                                      runtype)


def old_answer(code, runtype):
    """GeomConstraintModel::useBy and notUsedText as they were."""
    if code == 'ECCE-QM' and runtype == 'GeoVib':
        return ('not used by a GeoVib run (frequencies need an unconstrained '
                'minimum)')
    if runtype in ('Geometry', 'GeoVib'):
        return 'used'
    if code == 'ECCE-QM' and runtype.startswith('Transition State'):
        return 'not used by a transition-state search'
    return not_used_text(runtype)


def main():
    tmp = tempfile.TemporaryDirectory(dir=HERE)
    binary = sys.argv[1] if len(sys.argv) > 1 else os.path.join(tmp.name, 'use')
    if len(sys.argv) < 2:
        subprocess.check_call(['g++', '-std=c++17', '-Wall', '-I' + os.path.join(ROOT, 'include'),
                               os.path.join(HERE, 'constraint_use_test.C'), '-o', binary])

    def answers(kinds, runtypes, reasons, names):
        out = subprocess.run([binary, kinds, runtypes, reasons] + names, check=True,
                             stdout=subprocess.PIPE, text=True).stdout
        return dict(line.split('|', 1) for line in out.splitlines())

    bad = checked = 0
    for name in sorted(os.listdir(CAP)):
        if not name.endswith('.edml'):
            continue
        code = name[:-5]
        root = ET.parse(os.path.join(CAP, name)).getroot()
        text = lambda key: root.findtext('.//' + key) or ''
        names = sorted({r.text.strip() for r in root.iter('runtype') if r.text}
                       | {'Geometry', 'GeoVib', 'Energy', 'Transition State'})
        got = answers(text('ConstraintKinds'), text('ConstraintRuntypes'),
                      text('ConstraintsNotUsed'), names)
        runtypes, left = NEW.get(code, (None, ''))
        want = {n: later_answer(code, n) if code in LATER else
                old_answer(code, n) if runtypes is None else
                'used' if n in runtypes else not_used_text(n) for n in names}
        want['leftOut'] = left
        kinds = text('ConstraintKinds')
        if not kinds:
            print('FAIL %s: no ConstraintKinds' % code)
            bad += 1
        if (kinds != 'none') != (code in TAKES or code in NEW or code in LATER):
            print('FAIL %s: ConstraintKinds is %r' % (code, kinds))
            bad += 1
        for n in want:
            checked += 1
            if got.get(n) != want[n]:
                print('FAIL %s, %s: %r, not %r' % (code, n, got.get(n), want[n]))
                bad += 1
    # An older pack's .edml has no key.
    got = answers('', '', '', ['Geometry', 'GeoVib', 'Energy'])
    if got != {'leftOut': '', 'Geometry': 'used', 'GeoVib': 'used',
               'Energy': 'not used by an Energy run'}:
        print('FAIL without the keys: %r' % got)
        bad += 1
    print('%d answers, %d failures' % (checked, bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
