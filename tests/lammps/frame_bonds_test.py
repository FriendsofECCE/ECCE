#!/usr/bin/env python3
"""The bonds of each frame of a reactive run (#1177), FRAMEBONDS: LAMMPS' own
bond orders where the run has them, the distances otherwise, and molecules in
one piece.

Oracle: the molecules LAMMPS counted itself (fix reaxff/species, another part of
the program than fix reaxff/bonds) and, for the drawn picture, nothing longer
than a bond.  The run of the fixture was made with LAMMPS (22 Jul 2025): the
stored hydrogen burning, 4 ps, a frame every 0.4 ps.
"""
import collections
import gzip
import math
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import PARSERS, REPO, Checker      # noqa: E402
sys.path.insert(0, str(PARSERS))
import lammps_bonds                              # noqa: E402
import lammps_job                                # noqa: E402

check = Checker()
STORED = REPO / ('packs/LAMMPS/examples/reactive-dynamics/lammps-hydrogen-burning/stored/hydrogen_burning/Outputs')


def species(text):
    """{step: molecules} of a fix reaxff/species file."""
    out, names = {}, []
    for line in text.splitlines():
        words = line.split()
        if line.startswith('#'):
            names = words[4:]
        elif words:
            out[int(words[0])] = collections.Counter(dict(zip(names, map(int, words[3:]))))
    return out


def records(text):
    """[(positions, bonds)] of what lammps.geomtrace prints."""
    out = []
    for key, size, values in re.findall(r'key: (\w+)\nsize:\n([\d ]+)\n.*?values:\n(.*?)units:', text, re.S):
        rows = [[float(x) for x in line.split()] for line in values.splitlines()]
        if key == 'GEOMTRACE':
            out.append([rows, None, None])
        elif key == 'FRAMEBONDS':
            out[-1][1:] = [[(int(a) - 1, int(b) - 1) for a, b in rows if a], size]
    return out


def parse(text):
    done = subprocess.run([sys.executable, str(PARSERS / 'lammps.geomtrace')], input=text, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, universal_newlines=True)
    check(done.returncode == 0 and not done.stderr, 'the parser reads the frames', done.stderr)
    return records(done.stdout)


def counted(elements, bonds):
    out = collections.Counter()
    for group in lammps_bonds.molecules(len(elements), bonds)[0]:
        n = collections.Counter(elements[i] for i in group)
        out[''.join(e + (str(n[e]) if n[e] > 1 else '') for e in ('H', 'O') if n[e])] += 1
    return out


def longest(atoms, bonds):
    return max(math.dist(atoms[i], atoms[j]) for i, j in bonds)


def main():
    elements = ['H'] * 80 + ['O'] * 40
    # The job's own shell step puts the bonds of the kept frames before the frames.
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        for name in ('lammps.lammpstrj', 'lammps.bonds', 'lammps.species'):
            (folder / name).write_bytes(gzip.open(str(HERE / 'fixtures/reactive' / (name + '.gz'))).read())
        (folder / 'in').write_text('units real\npair_style reaxff NULL\ntimestep 0.1\nrun 40000\n')
        (folder / 'out').write_text('   Step          Time\n         0              0   1 2 3 4 5 6 7 8 9 10 11 12 13\n')
        script = (lammps_job.TIMESTEP + lammps_job.FRAMES).replace('@inFile@', 'in').replace('@outFile@', 'out')
        subprocess.run(['sh', '-c', script], cwd=str(folder), check=True)
        text = (folder / 'ecce-parse-traj.txt').read_text()
        want = species((folder / 'lammps.species').read_text())
    check(text.count('ECCE-TRAJ bonds') == 11 and 'ECCE-TRAJ reactive' in text, 'the job hands the bonds on', text[:300])
    frames = parse(text)
    check(len(frames) == 11 and all(f[2] == '1 240 2' for f in frames), 'one table of bonds a frame, all of one size')
    for frame, step in zip(frames, sorted(want)):
        found = counted(elements, frame[1])
        check(+found == +want[step], 'LAMMPS\' own molecules at step %d' % step, (found, want[step]))
    check(want[40000]['H2O'] > 0 or want[40000]['H2'] < 40, 'the run did react')

    # A run continued with another time step: its frame times go on from the
    # first row of ai.lammps' thermo table (21 columns), 5 ps at step 5000.
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        (folder / 'in').write_text('units metal\ntimestep 0.002\nrun 1000\n')
        (folder / 'out').write_text('   Step Time Temp PotEng KinEng TotEng Press Volume Density Lx Ly Lz Xy Xz Yz'
                                    ' Pxx Pyy Pzz Pxy Pxz Pyz\n      5000   5' + ' 1' * 19 + '\n')
        script = lammps_job.TIMESTEP.replace('@inFile@', 'in').replace('@outFile@', 'out') + 'ecceTimeStep\n'
        done = subprocess.run(['sh', '-c', script], cwd=str(folder), stdout=subprocess.PIPE,
                              universal_newlines=True, check=True)
    check(done.stdout.strip() == 'ECCE-TRAJ timestep 0.002 -5', 'a continued run keeps its time', done.stdout)
    check(max(longest(f[0], f[1]) for f in frames) < 2.2, 'no bond is drawn across the box')

    # Without bond orders: the stored run, by distances.
    stored = (STORED / 'lammps.lammpstrj').read_text()
    frames = parse('ECCE-TRAJ timestep 0.0001 0\nECCE-TRAJ reactive\n' + stored)
    want = species((STORED / 'lammps.species').read_text())
    same = sum(+counted(elements, f[1]) == +want[s] for f, s in zip(frames, sorted(want)))
    check(len(frames) == 101 and same >= 80, 'the distances give LAMMPS\' molecules in most frames', same)
    check(max(longest(f[0], f[1]) for f in frames) < 1.9, 'no bond is drawn across the box, by distances')
    centres = [[sum(f[0][i][k] for i in g) / len(g) for k in range(3)]
               for f in frames for g in lammps_bonds.molecules(120, f[1])[0]]
    check(all(-4.3 <= x <= 21.3 for c in centres for x in c), 'the molecules stay in the box')

    shown = re.findall(r'<step number="\d+">([^<]*)', (STORED.parent / 'Props/FRAMEBONDS').read_text())
    pairs = [list(zip(*[iter(int(x) - 1 for x in t.split() if x != '0')] * 2)) for t in shown]
    check(pairs == [f[1] for f in frames], 'the stored example has these bonds')

    plain = parse('ECCE-TRAJ timestep 0.0001 0\n' + stored)
    check(all(f[1] is None for f in plain) and plain[0][0] == frames[0][0], 'another run has no table, and starts the same')

    # A tilted cell, and a solid that goes on through its faces.
    v = [[10.0, 0, 0], [3.0, 9.0, 0], [-2.0, 1.0, 8.0]]
    atoms = [[0.2, 0.2, 0.2], [0.2 - 2 + 3 + 10 - 0.5, 0.2 + 1 + 9, 0.2 + 8]]
    pairs = lammps_bonds.near(['O', 'H'], atoms, v)
    moved, groups = lammps_bonds.whole(atoms, v, pairs)
    check(pairs == [(0, 1)] and groups == [[0, 1]] and abs(math.dist(*moved) - 0.5) < 1e-9, 'a tilted cell', (pairs, moved))
    chain = [[1.0 + 2 * n, 1, 1] for n in range(5)]
    pairs = lammps_bonds.near(['C'] * 5, chain, [[10.0, 0, 0], [0, 10.0, 0], [0, 0, 10.0]])
    moved, groups = lammps_bonds.whole(chain, [[10.0, 0, 0], [0, 10.0, 0], [0, 0, 10.0]], pairs)
    check(len(pairs) == 5 and len(groups) == 5 and moved == chain and
          len(lammps_bonds.drawn(['C'] * 5, moved, pairs)) == 4, 'an endless chain stays where it is', (pairs, groups))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
