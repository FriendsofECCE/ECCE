#!/usr/bin/env python3
"""results.h5 of plane-wave runs (#690): band path, density of states, cell, forces, stress.

    tests/resultsh5/bands_test.py <results_calc_test> <ecce-results>

A stored calculation is made from a program's output with ECCE's own parsers.
What `ecce-results write` stores is compared with the numbers in the output
itself, and a copy without the parsed properties must give the Band Structure
panel the same values from the file alone.  qe_nh_triclinic: Quantum ESPRESSO,
NH in a triclinic cell, triplet (no symmetry, two different spins, a full stress
tensor); si-bands and si-dos: ECCE-PW.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path[:0] = [str(REPO / 'tests' / 'parsers'), str(HERE)]
from qe_bands_test import properties  # noqa: E402
from run_calc_tests import strip_to_file  # noqa: E402

BASE = REPO / 'data/client/examples/genchem/diffraction/qe-quartz/stored/quartz'
EV, KBAR, BOHR = 27.211386245988, 294210.2648438959, 0.529177210903
TOLERANCE = 4096
NH = """title: nh
type: molecule
lattice_vectors:
3.4 0.1 0.2
0.5 3.8 -0.3
-0.4 0.6 4.3
num_atoms: 2
atom_info: symbol cart
atom_list:
N 0.1 0.2 0.3
H 0.6 0.9 0.95
"""
SI = """title: si
type: molecule
lattice_vectors:
0.0 2.715 2.715
2.715 0.0 2.715
2.715 2.715 0.0
num_atoms: 2
atom_info: symbol cart
atom_list:
Si 0.0 0.0 0.0
Si 1.3575 1.3575 1.3575
"""
TABLES = {'KPOINTS': ('K Point', 'Component', 'K1 K2 K3 Weight'), 'KEIGEN': ('K Point', 'Band', ''),
          'BANDPATH': ('Path Point', 'Component', 'Distance K1 K2 K3'), 'BANDS': ('Path Point', 'Band', ''),
          'BANDSBETA': ('Path Point', 'Band', ''), 'DOS': ('Energy Point', 'Component', 'Energy Density Integral'),
          'EGRADVEC': ('Atom', 'Coordinate', 'X Y Z')}
TABLES['DOSALPHA'] = TABLES['DOSBETA'] = TABLES['DOS']
VALUES = ('TE', 'EFERMI', 'BANDFILL', 'BANDFILLBETA', 'BANDGAP', 'VALENCETOP', 'CONDUCTIONBOTTOM')
failures = []


def check(ok, what, detail=''):
    print('%s %s%s' % ('ok:  ' if ok else 'FAIL:', what, '' if ok else ' (%s)' % (detail,)))
    if not ok:
        failures.append(what)


def far(a, b):
    return max(abs(x - y) for x, y in zip(a, b)) if a and len(a) == len(b) else 1e9


def calculation(folder, found, structure):
    shutil.copytree(BASE, folder, ignore=shutil.ignore_patterns('.DAV'))
    for name in ('Props', 'Outputs'):
        shutil.rmtree(folder / name)
        (folder / name).mkdir()
    (folder / 'Parameters' / 'chemsys.mvm').write_text(structure)
    for key, records in found.items():
        values, rows, units = records[-1]
        head = '<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
        units = units or 'NA'
        if key in VALUES:
            text = '<value name="%s" units="%s">%s</value>' % (key, units, values[0])
        elif key == 'STRESS':
            text = '<vector name="STRESS" rowLabel="Unknown" rowLabels="%s" rows="9" units="%s">%s</vector>' % (
                ' '.join(rows), units, ' '.join(values))
        elif key in TABLES:
            n = len(values) // len(rows)
            row, column, names = TABLES[key]
            text = ('<table columnLabel="%s" columnLabels="%s" columns="%d" name="%s" rowLabel="%s" rowLabels="%s" '
                    'rows="%d" units="%s">%s</table>' % (
                        column, names or ' '.join(str(i + 1) for i in range(n)), n, key, row, ' '.join(rows),
                        len(rows), units, '\n'.join(' '.join(values[i:i + n]) for i in range(0, len(values), n))))
        else:
            continue
        (folder / 'Props' / key).write_text(head + text + '\n')
        with open(folder / 'Props' / '.ecce-meta', 'a') as meta:
            meta.write('%s\thttp://www.emsl.pnl.gov/ecce:mime-type\t\ttext/xml\n' % key)


def levels(text):
    return [[float(v) for v in re.findall(r'-?\d+\.\d{4}', block)]
            for block in re.findall(r'bands \(ev\):\s*\n\s*\n((?:[ \d.-]+\n)+)', text)]


def quantumespresso(raw, d):
    """The file against the numbers pw.x printed, in the units of the format."""
    scf, rest = raw.split('ECCE band structure:')
    bands, dos = rest.split('ECCE density of states:')
    energy = float(re.search(r'^!\s+total energy\s+=\s+(\S+) Ry', scf, re.M)[1]) / 2
    check(far(d['geometry/energy'], [energy]) < 1e-8, 'energy %.8f hartree' % energy)
    alat = float(re.search(r'lattice parameter \(alat\)\s+=\s+(\S+)', scf)[1])
    cell = [alat * float(v) for m in re.findall(r'a\([123]\) = \((.*?)\)', scf)[:3] for v in m.split()]
    check(far(d['cell/lattice'], cell) < 1e-4, 'cell in bohr, a b c by rows', d['cell/lattice'])
    force = [float(v) for m in re.findall(r'force =(.*)', scf)[:2] for v in m.split()]
    check(far(d['gradient/0'], [-f / 2 for f in force]) < 1e-9, 'gradient = -force, hartree/bohr')
    rows = re.search(r'total\s+stress.*\n((?:.*\n){3})', scf)[1].split()
    stress = [float(v) for i, v in enumerate(rows) if i % 6 < 3]
    check(far(d['tensors/stress'], [s / 2 for s in stress]) < 2e-8, 'stress as printed, hartree/bohr^3',
          far(d['tensors/stress'], [s / 2 for s in stress]))
    printed = [v for k in levels(bands) for v in k]
    check(len(printed) == 2 * 6 * 6 and far(d['bands/energy'], [v / EV for v in printed]) < 1e-12,
          'band energies: %d, spin up then spin down' % len(printed))
    up, down = printed[:36], printed[36:]
    top = max(max(up[i * 6 + 3] for i in range(6)), max(down[i * 6 + 1] for i in range(6)))
    bottom = min(min(up[i * 6 + 4] for i in range(6)), min(down[i * 6 + 2] for i in range(6)))
    check(far(d['bands/gap'], [(bottom - top) / EV]) < 1e-12, 'gap between the 4 filled up and 2 filled down')
    k = [0, 0, 0, .166667, 0, 0, .333333, 0, 0, .5, 0, 0, .5, .25, .1, .5, .5, .2]
    check(far(d['bands/kpoint'], k) < 2e-6, 'k-points of the path in reciprocal lattice vectors')
    n = len(d['dos/energy'])
    edge = [float(v) for v in re.search(r'highest occupied, lowest unoccupied level \(ev\):\s+(\S+)\s+(\S+)', dos).groups()]
    middle = min(range(n), key=lambda i: abs(d['dos/energy'][i] - sum(edge) / 2 / EV))
    step = d['dos/energy'][1] - d['dos/energy'][0]
    count = [d['dos/integral'][s * n + middle] for s in range(3)]
    area = [step * sum(d['dos/density'][s * n:s * n + middle + 1]) for s in range(3)]
    check(far(count, [6, 4, 2]) < 1e-3, 'DOS: 6 electrons below the gap, 4 up and 2 down', count)
    check(far(area, [6, 4, 2]) < 1e-3, 'DOS in states per hartree: its area gives the same', area)


def main():
    exe, cli = (os.path.abspath(a) for a in sys.argv[1:3])
    with tempfile.TemporaryDirectory(prefix='resultsh5-bands-') as name:
        tmp = Path(name)
        env = dict(os.environ, ECCE_HOME=str(REPO), ECCE_REALUSER='resultsh5', ECCE_REALUSERHOME=str(tmp / 'home'))
        (tmp / 'home').mkdir()
        for case, source, desc, structure in (
                ('qe_nh_triclinic', HERE / 'fixtures/qe_nh_triclinic.pwout', 'qe.desc', NH),
                ('si-bands', REPO / 'tests/pw/ecce_golden/si-bands.epwout', 'eccepw.desc', SI),
                ('si-dos', REPO / 'tests/pw/ecce_golden/si-dos.epwout', 'eccepw.desc', SI)):
            print('== ' + case)
            full, bare = tmp / case, tmp / (case + '-bare')
            calculation(full, properties(source, desc), structure)
            r = subprocess.run([cli, 'write', str(full)], env=env, capture_output=True, text=True)
            h5 = full / 'Outputs' / 'results.h5'
            check(r.returncode == 0 and h5.exists(), 'results.h5 written', r.stdout + r.stderr)
            if not h5.exists():
                continue
            print('      ' + r.stdout.strip())
            size, raw = h5.stat().st_size, source.stat().st_size
            check(size <= raw + TOLERANCE, 'size %d of %d bytes of output' % (size, raw))
            out = subprocess.run([cli, 'dump', str(h5)], env=env, capture_output=True, text=True).stdout
            d = {}
            for line in out.splitlines():
                word = line.split()
                if '/' in word[0] and not word[0].startswith('provenance'):
                    d[word[0]] = [float(v) for v in word[2:]]
            if desc == 'qe.desc':
                quantumespresso(source.read_text(), d)
            shutil.copytree(full, bare)
            strip_to_file(str(bare))
            r = subprocess.run([exe, 'fileonly', '%s=%s' % (full, bare)], env=env, capture_output=True, text=True)
            print(r.stdout[-6000:], end='')
            check(r.returncode == 0 and 'BANDFILL' in r.stdout, 'the panel reads the file alone', r.stderr[-300:])
    print('%d failure(s)' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
