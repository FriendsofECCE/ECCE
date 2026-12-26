#!/usr/bin/env python3
"""From a CIF with 0.33333 for 1/3 to a plane-wave input: the symmetry survives (#1525).

    tests/cifio/cif_symmetry_test.py cifio [ecce-pw]

LiTiS2 has 12 operations. The input ECCE writes must hold enough digits, and
ECCE-PW must find all of them; with 0.33333 as it stands it finds 4.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
PSEUDO = REPO / 'third_party/pseudodojo/pbe'
PARAM = {'title': 'test', 'Category': 'PW', 'Theory': 'PW', 'RunType': 'Energy', 'Charge': 0,
         'ES.Theory.PW.Occupations': 'Smearing (metal)'}
# The names ai.cp2k looks up, so that the test needs no installed CP2K data.
LIBRARY = {'BASIS_MOLOPT': 'DZVP-MOLOPT-SR-GTH', 'GTH_POTENTIALS': 'GTH-PBE'}
VALENCE = {'Li': 3, 'S': 6, 'Ti': 12}
failures = 0


def check(ok, what, said=''):
    global failures
    print(('ok   ' if ok else 'FAIL ') + what + ('' if ok else '\n' + str(said)[-1500:]))
    failures += not ok


def run(command, folder):
    env = dict(os.environ, OMP_NUM_THREADS='2', ECCE_HOME=os.environ.get('ECCE_HOME', str(REPO)))
    proc = subprocess.run(command, cwd=str(folder), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          universal_newlines=True)
    return proc.returncode, proc.stdout


def written(folder, code, suffix, template):
    """The deck ai.<code> writes for x.frag."""
    (folder / ('x.' + suffix)).write_bytes((PARSERS / template).read_bytes())
    status, said = run([sys.executable, str(PARSERS / ('ai.' + code)), '-p', '-f', '-n', 'x', '-t', 'x.' + suffix], folder)
    check(status == 0, code + ': input written', said)
    return (folder / ('x.' + suffix)).read_text()


def off_axis(text):
    """How far the two sulfurs are from (1/3, 2/3) and (2/3, 1/3), in angstrom."""
    rows = [[float(v) for v in m] for m in re.findall(r'^\s*S\s+(\S+)\s+(\S+)\s+(\S+)\s*$', text, re.M)]
    a, b = 3.459, 3.459 * 3 ** .5
    want = [(0, b / 3), (a / 2, b / 6)]
    return max([99.] if len(rows) != 2 else [max(abs(r[0] - w[0]), abs(r[1] - w[1])) for r, w in zip(rows, want)])


def main():
    cifio, program = os.path.abspath(sys.argv[1]), sys.argv[2:]
    with tempfile.TemporaryDirectory() as top:
        top = Path(top)
        status, said = run([cifio, '--mvm', str(REPO / 'tests/fixtures/cif/litis2.cif'), 'x.frag'], top)
        check(status == 0 and said.count('exact fraction') == 1, 'litis2: read, one line', said)
        for name, family in LIBRARY.items():
            (top / name).write_text(''.join('%s %s %s-q%d\n' % (el, family, family, q)
                                            for el, q in VALENCE.items()))
        param = dict(PARAM, **{'ES.Theory.PW.PseudoDir': PSEUDO, 'ES.Theory.GPW.LibraryDir': top})
        (top / 'x.param').write_text(''.join('%s: %s\n' % kv for kv in param.items()))
        deck = written(top, 'eccepw', 'epwin', 'eccepw.tpl')
        # ECCE-PW compares positions to 1e-5 bohr, Quantum ESPRESSO to 1e-5 of the cell.
        for code, text in (('eccepw', deck), ('qe', written(top, 'qe', 'pwin', 'qe.tpl')),
                           ('cp2k', written(top, 'cp2k', 'inp', 'cp2k.tpl'))):
            check(off_axis(text) < 1e-7, code + ': sulfur on the threefold axes', text)
        if program:
            for name in re.findall(r'^pseudo \S+ (\S+)', deck, re.M):
                shutil.copy(str(PSEUDO / name), str(top))
            # Few waves and one step: the counts are printed first.
            text = re.sub(r'^cutoff .*', 'cutoff 12 ry', deck, flags=re.M)
            text = re.sub(r'^kpoints .*', 'kpoints 6 6 4', text, flags=re.M) + '\nmax_iterations 1\n'
            (top / 'x.epwin').write_text(text)
            status, said = run([os.path.abspath(program[0]), '--threads', '2', 'x.epwin'], top)
            check(re.search(r'^Symmetry +12 operations\b', said, re.M), 'ECCE-PW: 12 operations', said)
            print('     ' + ' '.join(re.findall(r'^k-points.*', said, re.M)))
    print('FAILED' if failures else 'PASSED')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
