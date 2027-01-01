#!/usr/bin/env python3
"""A Gaussian rigid scan is read when the title is wrapped (#818).

    tests/parsers/g16_rigid_title_test.py

ai.gauss16 appends "ecce-rigid-scan <kind> <value>" to the user's title, and
Gaussian wraps a title longer than 70 columns onto an indented second line.
The H2 scan fixture is given a long title that puts the value on that line;
the six points must still be read.
"""
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SCRIPT = os.path.join(REPO, 'scripts', 'parsers', 'gaussian-16.rigidscan')
FIXTURE = os.path.join(HERE, 'fixtures', 'gaussian-16', 'rigid_scan_h2.log')
LONG = b'Hydrogen molecule, bond length scan at HF/3-21G for lab one'


def coords(text):
    with tempfile.TemporaryDirectory() as work:
        p = subprocess.run([sys.executable, SCRIPT, '.', 'Energy', 'SCF', 'RHF', '0'],
                           input=text, capture_output=True, cwd=work)
    m = re.search(rb'^key: SCANCOORD\n.*?^values:\n(.*?)^units:', p.stdout, re.M | re.S)
    return m[1].split() if m else []


def main():
    text = open(FIXTURE, 'rb').read()
    want = coords(text)
    # " h2 rigid ecce-rigid-scan bond 0.500000" -> two lines, the value on the second
    wrapped, n = re.subn(rb'^ h2 rigid (ecce-rigid-scan bond) (\S+)$',
                         lambda m: b' ' + LONG + b' ' + m[1] + b'\n  ' + m[2], text, flags=re.M)
    got = coords(wrapped)
    ok = len(want) == 6 and n >= 6 and got == want
    print('%s wrapped title: %s, plain title: %s' % ('ok  ' if ok else 'FAIL', got, want))
    print('PASSED' if ok else 'FAILED')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
