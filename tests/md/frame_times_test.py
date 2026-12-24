#!/usr/bin/env python3
"""Energies and frames written at unequal intervals keep their own times (#1181).

The parts of the ECCE-MD, LAMMPS and GROMACS jobs that thin a trajectory run on
small ones, then the parser scripts; FrameTimes.H (results.h5, the Geometry
Trace) is compiled with the compiler given as argument, else c++.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
sys.path.insert(0, str(PARSERS))
import eccemd_job                                                  # noqa: E402
import lammps_job                                                  # noqa: E402

failures = 0


def check(good, what):
    global failures
    failures += not good
    print(('ok   ' if good else 'FAIL ') + what)


def run(command, folder, text=''):
    done = subprocess.run(command, cwd=str(folder), input=text, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          universal_newlines=True)
    if done.stderr:
        print(done.stderr)
    return done.stdout


def times(script, folder):
    """(the FRAMETIME values, the number of GEOMTRACE records) of the thinned trajectory."""
    out = run([sys.executable, str(PARSERS / script)], folder, (folder / 'ecce-parse-traj.txt').read_text())
    return [float(t) for t in re.findall(r'key: FRAMETIME\nsize:\n1\nvalues:\n (\S+)\nunits:\nps\nEND', out)], \
        out.count('key: GEOMTRACE')


def near(a, b):
    return len(a) == len(b) and all(abs(x - y) < 1e-6 for x, y in zip(a, b))


def kept(n):
    """The frames of n that ECCE-MD and LAMMPS jobs keep: every k-th and the last."""
    every = (n - 2) // 100 + 1 if n > 101 else 1
    return sorted(set(range(0, n, every)) | {n - 1})


def eccemd(folder):
    for runtype, n in (('md', 4), ('md', 251), ('minimize', 4)):
        (folder / 'run').write_text('runtype %s\n# ecce-atom Ar argon 0 0 1.0 1.0 1.0\natoms\nAr 0.1 0.1 0.1\nend\n' % runtype)
        (folder / 'eccemd.gro').write_text(''.join(
            'argon, t= %.6f\n    1\n    1AR     AR    1   0.1000   0.1000   0.1000\n   3.00000   3.00000   3.00000\n'
            % (0.7 * i) for i in range(n)))
        run(['sh', '-c', eccemd_job.FRAMES.replace('@inFile@', 'run')], folder)
        got, frames = times('eccemd.geomtrace', folder)
        want = [0.7 * i for i in kept(n)]
        check(frames == len(want) and near(got, want if runtype == 'md' else []), 'ECCE-MD, %s, %d frames' % (runtype, n))


def lammps(folder):
    for text, n, ps in (('units real\ntimestep 0.5\nrun 100\n', 4, 0.0005), ('units metal\ntimestep 0.002\nrun 9\n', 251, 0.002),
                        ('units real\ntimestep 1\nminimize 0 1 9 9\n', 4, 0), ('units lj\ntimestep 0.01\nrun 9\n', 4, 0),
                        ('units real\ntimestep 1\nrun 9\ntimestep 2\nrun 9\n', 4, 0)):
        (folder / 'run').write_text(text)
        (folder / 'lammps.lammpstrj').write_text(''.join(
            'ITEM: TIMESTEP\n%d\nITEM: NUMBER OF ATOMS\n1\nITEM: BOX BOUNDS pp pp pp\n0 9\n0 9\n0 9\n'
            'ITEM: ATOMS id element xu yu zu\n1 Ar 1 1 1\n' % (300 * i) for i in range(n)))
        # The job reads step and time of the first row of the table.
        (folder / 'out').write_text(' '.join(['0'] * 15) + '\n')
        run(['sh', '-c', (lammps_job.TIMESTEP + lammps_job.FRAMES).replace('@inFile@', 'run').replace('@outFile@', 'out')], folder)
        got, frames = times('lammps.geomtrace', folder)
        check(frames == len(kept(n)) and near(got, [300 * i * ps for i in kept(n)] if ps else []),
              'LAMMPS, %s, %d frames' % (text.replace('\n', '; '), n))


def gromacs(folder):
    awk = re.search(r'''awk -v nfr="\$nfr"[^']* '(BEGIN.*?)' ecce_traj_new\.pdb''', (REPO / 'scripts/gensub').read_text()).group(1)
    for title, n in (('TITLE     NaCl at t= 5 in water t=%10.5f step= %d\n', 250), ('TITLE     NaCl\n', 4)):
        timed = '%' in title
        (folder / 'x.pdb').write_text(''.join(
            (title % (2.5 * i, 1250 * i) if timed else title) +
            'CRYST1   30.000   30.000   30.000  90.00  90.00  90.00 P 1           1\n'
            'ATOM      1  NA  NA      1       1.000   2.000   3.000  1.00  0.00          Na\nTER\nENDMDL\n' for i in range(n)))
        (folder / 'ecce-parse-traj.txt').write_text(run(['awk', '-v', 'nfr=%d' % n, awk, 'x.pdb'], folder))
        got, frames = times('gromacs.geomtrace', folder)
        every = (n + 99) // 100
        want = sorted(set(range(0, n, every)) | {n - 1})
        check(frames == len(want) and near(got, [2.5 * i for i in want] if timed else []),
              'GROMACS, %d frames, %s time' % (n, 'with' if timed else 'without'))


PROGRAM = r'''
#include "tdat/FrameTimes.H"
#include <cstdio>
using namespace FrameTimes;
int main() {
  const std::vector<double> t = {0, 0.2, 0.4, 0.6, 0.8, 1.0, 1.2}, v = {10, 11, 12, 13, 14, 15, 16};
  int bad = 0;
  auto is = [&](bool good, const char *what) { if (!good) { bad++; std::puts(what); } };
  is(atFrames({0, 0.6, 1.2}, t, v) == std::vector<double>({10, 13, 16}), "a frame takes the row of its time");
  is(atFrames({0, 0.5, 1.0}, t, v).empty(), "a frame between two rows has no energy");
  // As many frames as rows, at other times: once paired by number.
  is(atFrames({0, 0.4, 0.8, 1.2, 1.6, 2.0, 2.4}, t, v).empty(), "equal numbers are not equal times");
  is(atFrames({0}, t, {1, 2}).empty(), "a series of another length");
  is(atFrames({0, 1}, {0, 1, 1, 2}, {1, 2, 3, 4}) == std::vector<double>({1, 3}), "the later of a repeated time");
  is(nearest(t, 0.71) == 4 && nearest(t, 99) == 6 && nearest({}, 1) == -1, "nearest");
  // Single-precision times of an .xtc against the log's decimals; 1 fs apart.
  is(same(99999.8, (float)99999.8) && !same(0.001, 0.002), "same");
  return bad;
}
'''


def pairing(folder):
    compiler = sys.argv[1] if len(sys.argv) > 1 else shutil.which('c++')
    (folder / 'x.C').write_text(PROGRAM)
    subprocess.run([compiler, '-std=c++17', '-x', 'c++', '-I', str(REPO / 'include'), 'x.C', '-o', 'x'], cwd=str(folder), check=True)
    done = subprocess.run([str(folder / 'x')], stdout=subprocess.PIPE, universal_newlines=True)
    check(done.returncode == 0, 'FrameTimes.H ' + done.stdout)


with tempfile.TemporaryDirectory() as name:
    for test in (eccemd, lammps, gromacs, pairing):
        test(Path(name))
print('%d failed' % failures if failures else 'all passed')
sys.exit(failures > 0)
