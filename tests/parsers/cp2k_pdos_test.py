#!/usr/bin/env python3
"""#704: density of states by element, site and shell from the .pdos files of CP2K.

mgo: the conventional cell with the labels Mg1 and O1 and one oxygen without a label.
o2, fe: unrestricted runs of CP2K 2023.1, whose files are PROJECT-ALPHA_k1-1.pdos and PROJECT-BETA_list1-1.pdos."""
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

    # O2 with two unpaired electrons, bcc iron with smearing: electrons and difference of the spins.
    for case, electrons, moment, labels in (('o2', 12, 2, ['O/O1/', 'O/O2/']), ('fe', 32, 0, ['Fe/Fe1/', 'Fe/Fe2/'])):
        f = run(FIXTURES / case, case)
        names, parts = f['DOSELEMENT']
        up, down, both = f['DOSALPHA'][1], f['DOSBETA'][1], f['DOS'][1]
        check([n[:-1] for n in names[1::len(names) // 2]] == labels and f['DOSELEMENTALPHA'][0] == names == f['DOSELEMENTBETA'][0],
              case + ': the sites of both spins', names)
        check(len(up) == len(down) == len(both) and max(abs(a[1] + b[1] - t[1]) for a, b, t in zip(up, down, both)) < 1e-5,
              case + ': both spins add up to the total')
        worst = max(abs(a + b - t) for x, y, z in zip(f['DOSELEMENTALPHA'][1], f['DOSELEMENTBETA'][1], parts) for a, b, t in zip(x[1:], y[1:], z[1:]))
        check(worst < 1e-5 and max(abs(sum(p[1:]) - t[1]) for p, t in zip(parts, both)) < 1e-3, case + ': so do the parts', worst)
        half = len(names) // 2
        # The two 3s levels of iron lie so close that each prefers one atom by a percent.
        apart = max(abs(p[1 + i] - p[1 + half + i]) for p in parts for i in range(half))
        check(apart < 0.05, case + ': the two atoms are alike', apart)
        level = f['EFERMI'][1][0][0] if case == 'fe' else (f['VALENCETOP'][1][0][0] + f['CONDUCTIONBOTTOM'][1][0][0]) / 2
        below = [min(rows, key=lambda r: abs(r[0] - level))[2] for rows in (up, down)]
        if case == 'o2':
            check(abs(sum(below) - electrons) < 0.01 and abs(below[0] - below[1] - moment) < 0.01, 'o2: 12 electrons, two unpaired', below)
        else:
            check(abs(sum(below) - electrons) < 1 and below[0] - below[1] > 1, 'fe: 32 electrons, more of them up', below)
            check('VALENCETOP' not in f, 'fe: a Fermi level, no gap')

    with tempfile.TemporaryDirectory() as name:
        for path in (FIXTURES / 'o2').glob('o2-ALPHA*'):
            shutil.copy(str(path), name)
        check(not run(name, 'o2'), 'one spin alone gives no density of states')

    print('FAILED' if failures else 'PASSED')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
