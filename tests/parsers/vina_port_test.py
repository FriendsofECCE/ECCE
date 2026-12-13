#!/usr/bin/env python3
"""Byte parity for the two small Vina helpers ported from Perl (#868).

dock.poses reads a pose frame from stdin and writes the GEOMTRACE and
POSESCORE property blocks; vina.launchpp checks a staged deck's search box at
launch time and either says nothing or prints ECCE-LAUNCH-WARNING.  Neither
may change a byte in the port: the Perl originals are kept beside this test
(tests/parsers/perl/) and run over the same inputs whenever perl is there,
and the answers they gave are the golden for a machine with no perl at all --
which is the point of the port.

    python3 tests/parsers/vina_port_test.py
    python3 tests/parsers/vina_port_test.py --capture-perl   (needs perl)
"""
import argparse
import base64
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
SCRIPTS = REPO / 'scripts/parsers'
PERL = Path(__file__).resolve().parent / 'perl'
GOLDEN = Path(__file__).resolve().parent / 'expected' / 'vina-port.json'

FRAME = b"""ECCE-DOCK-FRAME 1 4
score: -9.432
C 1.000000 2.000000 3.000000
Cl -1.500000 0.250000 4.000000
N 0.000000 -0.000000 0.000000
H 12.345678 -9.876543 0.500000
"""

FRAG = b"""title: t
type: molecule
num_atoms: 4
atom_info: symbol cart
atom_list:
C 0.0000000000 0.0000000000 0.0000000000
C 1.0000000000 0.0000000000 0.0000000000
C 0.0000000000 1.0000000000 0.0000000000
N 40.0000000000 40.0000000000 40.0000000000
"""

DECK = b"""receptor = receptor.pdbqt
ligand = ligand.pdbqt
center_x = 0.5
center_y = 0.5
center_z = 0.0
size_x = 16.0
size_y = 16.0
size_z = 16.0
#| RECEPTOR_ATOMS=1-3
#| BOX_AUTO=1
"""


def cases():
    """name -> (script, argv, stdin, files in the run directory)."""
    yield 'poses/one-frame', 'dock.poses', ['k', 'Docking', 'DOCK', 'Vina'], FRAME, {}
    yield 'poses/no-score', 'dock.poses', [], FRAME.replace(b'score: -9.432\n', b''), {}
    yield 'poses/no-atoms', 'dock.poses', [], b'score: -1.0\n', {}
    yield 'poses/junk', 'dock.poses', [], b'nothing here\nscore: x\n', {}
    yield 'poses/int-score', 'dock.poses', [], b'score: -9\nC 1.000000 2.000000 3.000000\n', {}
    yield 'poses/two-letter', 'dock.poses', [], b'score: -2.5\nCl 1.000000 2.000000 3.000000\nFe -1.000000 0.000000 0.000000\n', {}
    param = b'inputFile: vina.vinain\n'
    yield ('launch/box-off-site', 'vina.launchpp', ['-p', 'p.param'], b'',
           {'p.param': param, 'vina.vinain': DECK, 'vina.vinafrag': FRAG})
    yield ('launch/box-on-site', 'vina.launchpp', ['-p', 'p.param'], b'',
           {'p.param': param,
            'vina.vinain': DECK.replace(b'#| RECEPTOR_ATOMS=1-3',
                                        b'#| RECEPTOR_ATOMS=1-3,1-3,1-3,1-3'),
            'vina.vinafrag': FRAG})
    yield ('launch/manual-box', 'vina.launchpp', ['-p', 'p.param'], b'',
           {'p.param': param, 'vina.vinain': DECK.replace(b'BOX_AUTO=1', b'BOX_AUTO=0'),
            'vina.vinafrag': FRAG})
    yield ('launch/no-param', 'vina.launchpp', [], b'', {})
    yield ('launch/no-deck', 'vina.launchpp', ['-p', 'p.param'], b'', {'p.param': param})
    yield ('launch/no-frag', 'vina.launchpp', ['-p', 'p.param'], b'',
           {'p.param': param, 'vina.vinain': DECK})
    yield ('launch/bad-ranges', 'vina.launchpp', ['-p', 'p.param'], b'',
           {'p.param': param,
            'vina.vinain': DECK.replace(b'RECEPTOR_ATOMS=1-3', b'RECEPTOR_ATOMS=1-x'),
            'vina.vinafrag': FRAG})
    yield ('launch/no-receptor-atoms', 'vina.launchpp', ['-p', 'p.param'], b'',
           {'p.param': param,
            'vina.vinain': DECK.replace(b'#| RECEPTOR_ATOMS=1-3\n', b''),
            'vina.vinafrag': FRAG})
    yield ('launch/atom-past-end', 'vina.launchpp', ['-p', 'p.param'], b'',
           {'p.param': param,
            'vina.vinain': DECK.replace(b'RECEPTOR_ATOMS=1-3', b'RECEPTOR_ATOMS=1-9'),
            'vina.vinafrag': FRAG})
    yield ('launch/no-size', 'vina.launchpp', ['-p', 'p.param'], b'',
           {'p.param': param,
            'vina.vinain': DECK.replace(b'size_x = 16.0\n', b''),
            'vina.vinafrag': FRAG})
    yield 'launch/version', 'vina.launchpp', ['-v'], b'', {}


def run(script, argv, data, files, work, perl=False):
    work.mkdir(parents=True, exist_ok=True)
    for name, content in files.items():
        (work / name).write_bytes(content)
    command = (['perl', str(PERL / (script + '.pl'))] if perl
               else [sys.executable, str(SCRIPTS / script)]) + argv
    result = subprocess.run(command, cwd=str(work), input=data,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return {'stdout': base64.b64encode(result.stdout).decode(),
            'stderr': base64.b64encode(result.stderr).decode(),
            'rc': result.returncode}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--capture-perl', action='store_true')
    args = parser.parse_args()
    perl = shutil.which('perl')
    if args.capture_perl and not perl:
        print('SKIP: no perl to capture from')
        return 77
    golden = {} if args.capture_perl else json.loads(GOLDEN.read_text())
    results = {}
    bad = []
    with tempfile.TemporaryDirectory(prefix='vina-port-') as tmp:
        for name, script, argv, data, files in cases():
            here = Path(tmp) / name.replace('/', '-')
            got = run(script, argv, data, files, here / 'py')
            results[name] = got
            if args.capture_perl:
                continue
            want = golden.get(name)
            if want != got:
                bad.append('%s: python differs from the stored Perl answer' % name)
            if perl:
                live = run(script, argv, data, files, here / 'pl', perl=True)
                if live != got:
                    bad.append('%s: python differs from the Perl original here' % name)
    if args.capture_perl:
        with tempfile.TemporaryDirectory(prefix='vina-capture-') as tmp:
            for name, script, argv, data, files in cases():
                results[name] = run(script, argv, data, files,
                                    Path(tmp) / name.replace('/', '-'), perl=True)
        GOLDEN.write_text(json.dumps(results, indent=1, sort_keys=True) + '\n')
        print('CAPTURED: %d Perl answers' % len(results))
        return 0
    for line in bad:
        print('FAIL  ' + line)
    print('FAILED' if bad else
          'PASSED: %d cases, byte for byte%s' %
          (len(results), ', against the Perl original too' if perl else ''))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
