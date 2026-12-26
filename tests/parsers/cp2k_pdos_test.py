#!/usr/bin/env python3
"""#704: density of states by element, site and shell from the .pdos files of CP2K 2025.1.

mgo: the conventional cell with the labels Mg1 and O1 and one oxygen without a label.
Both spins: the same files under the names of an unrestricted run, one up-spin orbital emptied for down."""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PARSER = HERE.parent.parent / 'scripts' / 'parsers' / 'cp2k.pdos'
FIXTURES = HERE / 'fixtures' / 'cp2k' / 'pdos'
failures = []


def check(ok, what, value=''):
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what), '' if ok else value)
    if not ok:
        failures.append(what)


def run(where, project):
    out = subprocess.run([sys.executable, str(PARSER)], cwd=str(where), universal_newlines=True, stdout=subprocess.PIPE,
                         input=' GLOBAL| Project name            %s\n' % project).stdout
    found = {}
    for m in re.finditer(r'key: (\S+)\nsize:\n(.*?)\n(?:.*?columnlabels:\n(.*?)\n)?values:\n(.*?)\nunits', out, re.S):
        v, n = [float(x) for x in m[4].split()], int(m[2].split()[-1])
        found[m[1]] = (m[3].split() if m[3] else [], [v[i:i + n] for i in range(0, len(v), n)])
    return found


def states(found, key, low, high):
    names, rows = found[key]
    return {name: sum(r[i] * 0.05 for r in rows if low < r[0] < high) for i, name in enumerate(names) if i}


def main():
    m = run(FIXTURES / 'mgo', 'mgo')
    names, parts = m['DOSELEMENT']
    total = m['DOS'][1]
    check(names[1:3] == ['Mg/Mg1/s', 'Mg/Mg1/p'] and 'O/O1/p' in names and 'O/O8/p' in names, 'element, label and shell in every column', names)
    worst = max(abs(sum(p[1:]) - t[1]) for p, t in zip(parts, total))
    check(len(parts) == len(total) and worst < 1e-4, 'the parts add up to the total', worst)
    top = m['VALENCETOP'][1][0][0]
    band = states(m, 'DOSELEMENT', -200, top + 0.45)
    # Occupation times share, summed over the filled orbitals of the files themselves.
    check(abs(band['O/O1/p'] - 16.294) < 0.05 and abs(band['O/O8/p'] - 5.643) < 0.05, 'p electrons on the three atoms O1 and on O8', band)
    electrons = [t for t in total if t[0] < top + 0.4][-1][2]
    check(abs(electrons - 64) < 1.5, '64 electrons below the gap', electrons)

    with tempfile.TemporaryDirectory() as name:
        for path in (FIXTURES / 'mgo').glob('*'):
            if 'list' not in path.name and path.suffix == '.pdos':
                shutil.copy(str(path), name)
        k = run(name, 'mgo')
        check(k['DOSELEMENT'][0][1:3] == ['Mg/Mg/s', 'Mg/Mg/p'], 'a deck of another origin: by kind', k['DOSELEMENT'][0])
        check(not run(name, 'other'), 'files of another project are left alone')

    with tempfile.TemporaryDirectory() as name:
        for path in (FIXTURES / 'mgo').glob('*.pdos'):
            text = path.read_text()
            for spin in ('ALPHA', 'BETA'):
                one = re.sub(r'^( +(\d+) +\S+ +)2\.000000', lambda m: m[1] + ('0.000000' if spin == 'BETA' and m[2] == '32' else '1.000000'), text, flags=re.M)
                (Path(name) / path.name.replace('mgo-', 'mgo-%s_' % spin)).write_text(one)
        shutil.copy(str(FIXTURES / 'mgo' / 'cp2k.cp2kin'), name)
        f = run(name, 'mgo')
        up, down = f['DOSALPHA'][1], f['DOSBETA'][1]
        check(len(up) == len(down) == len(f['DOS'][1]) and
              max(abs(a[1] + b[1] - t[1]) for a, b, t in zip(up, down, total)) < 1e-4, 'both spins add up to the total')
        check(f['DOSELEMENTALPHA'][0] == names and abs(f['VALENCETOP'][1][0][0] - top) < 1e-4, 'both spins: the same columns and top')
        for path in Path(name).glob('*BETA*'):
            path.unlink()
        check(not run(name, 'mgo'), 'one spin alone gives no density of states')

    print('FAILED' if failures else 'PASSED')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
