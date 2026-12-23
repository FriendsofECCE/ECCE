#!/usr/bin/env python3
"""Every frame of an MD run comes with its box, from (0,0,0) and around the atoms (#1181).

The Viewer draws LATTICEVEC at the origin beside GEOMTRACE, whichever code ran, so
the parser scripts of ECCE-MD, LAMMPS and GROMACS must give both in one form.
"""
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
FRAMES = 'ecce-parse-traj.txt'
failures = 0


def check(good, what):
    global failures
    failures += not good
    print(('ok   ' if good else 'FAIL ') + what)


def tables(script, text, trace='GEOMTRACE'):
    """{key: [rows of each record]} of the two tables, and what their units are."""
    out = subprocess.run([sys.executable, str(PARSERS / script)], input=text, stdout=subprocess.PIPE,
                         universal_newlines=True, check=True).stdout
    found, units = {trace: [], 'LATTICEVEC': []}, set()
    for key, rows, unit in re.findall(r'key: (%s|LATTICEVEC)\n' % trace + r'.*?\nvalues:\n(.*?)\nunits:\n(\S+)\nEND', out, re.S):
        found[key].append([[float(x) for x in row.split()] for row in rows.split('\n')])
        units.add(unit)
    return found[trace], found['LATTICEVEC'], units


def fractions(r, v):
    c = r[2] / v[2][2]
    b = (r[1] - c * v[2][1]) / v[1][1]
    return (r[0] - b * v[1][0] - c * v[2][0]) / v[0][0], b, c


def gromacs():
    """Two waters in a cell that shrinks from 20 A, with angles of 90, 90 and 60 degrees."""
    text = ''
    for i, a in enumerate((20.0, 19.5, 19.0)):
        text += 'ECCE-TRAJ frame %d atoms 6 time %g\nECCE-TRAJ box %g %g %g 90 90 60\n' % (i + 1, i, a, a, a)
        for x in (2.0, 15.0):
            text += 'O %g 5 5\nH %g 5.8 5\nH %g 5 5.9\n' % (x, x + .6, x - .3)
        text += 'ECCE-TRAJ end\n'
    return text


def beads():
    """Two chains of beads in a box of 6 sigma that grows; the frames hold no element."""
    text = ''
    for i, a in enumerate((6.0, 6.2, 6.4)):
        text += ('ITEM: TIMESTEP\n%d\nITEM: NUMBER OF ATOMS\n4\nITEM: BOX BOUNDS pp pp pp\n-%g %g\n-%g %g\n-%g %g\n'
                 'ITEM: ATOMS id mol type xu yu zu\n' % ((100 * i,) + (a / 2, a / 2) * 3))
        for n, (m, x, y) in enumerate(((1, 1, 1), (1, 1.9, 1), (2, -1, -2), (2, -1.9, -2)), 1):
            text += '%d %d 1 %g %g %g\n' % (n, m, x, y, 0.5 + 0.1 * i)
    return text


def main():
    kept = {'ECCE-MD': ('eccemd.geomtrace', (REPO / 'tests/md/ecce_results/water-npt' / FRAMES).read_text()),
            'LAMMPS': ('lammps.geomtrace', (REPO / 'tests/lammps/fixtures/npt' / FRAMES).read_text()),
            'GROMACS': ('gromacs.geomtrace', gromacs())}
    for code, (script, text) in kept.items():
        trace, cells, units = tables(script, text)
        check(len(trace) == len(cells) > 1 and units == {'Angstrom'}, '%s: %d frames, %d boxes' % (code, len(trace), len(cells)))
        check(all(len(v) == 3 and all(len(r) == 3 for r in v) for v in cells) and
              all(v[0][1] == v[0][2] == v[1][2] == 0 < min(v[0][0], v[1][1], v[2][2]) for v in cells),
              code + ': three vectors, a along x and b in the xy plane')
        check(len({v[0][0] for v in cells}) > 1, code + ': the box changes at constant pressure')
        f = [x for atoms, v in zip(trace, cells) for r in atoms for x in fractions(r, v)]
        middle = sum(f) / len(f)
        check(min(f) > -0.25 and max(f) < 1.25 and 0.25 < middle < 0.75,
              '%s: the atoms are in the box, from %.2f to %.2f of its edges' % (code, min(f), max(f)))
    trace, cells, units = tables('lammps.geomtrace', beads(), 'BEADTRACE')
    check(len(trace) == len(cells) == 3 and units == {'sigma'}, 'LAMMPS beads: 3 frames, 3 boxes, both in sigma')
    check([v[0][0] for v in cells] == [6.0, 6.2, 6.4] and all(v[1][1] == v[2][2] == v[0][0] for v in cells),
          'LAMMPS beads: the box is the one of the run, from (0,0,0)')
    f = [x for atoms, v in zip(trace, cells) for r in atoms for x in fractions(r, v)]
    check(min(f) >= 0 and max(f) <= 1, 'LAMMPS beads: the beads are in the box, from %.2f to %.2f' % (min(f), max(f)))
    return failures


sys.exit(main() != 0)
