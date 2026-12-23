#!/usr/bin/env python3
"""The frames of a running GROMACS job (#752), without gmx.

The trajectory function of gensub runs on a growing traj.xtc (a fake gmx, whose
xtc is a PDB file already): ecce-live-traj.txt only grows, holds no frame twice,
keeps within its size, and its frames are those of the file made at the end.
Then gromacs.livetrace takes that file in pieces cut at any line, as the monitor
sends it: together they give what gromacs.geomtrace makes of the whole file.
Offset 0 starts over.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PARSERS = ROOT / 'scripts/parsers'
failures = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        failures.append(what)


def function():
    """The shell text gensub writes, from liveMdp to the end of ecceTraj."""
    source = (ROOT / 'scripts/gensub').read_text()
    start = source.rindex('\n', 0, source.index('liveMdp() {'))
    end = source.index("retval += '  trajPid=", start)

    class Self:
        @staticmethod
        def t(text):
            return text
    lines = '\n'.join(line.strip() if line.strip().startswith(('retval', '#')) else line
                      for line in source[start:end].rstrip().split('\n'))
    scope = {'self': Self, 'retval': ''}
    exec(lines, scope)
    return scope['retval']


def pdb(first, last, atoms):
    return ''.join(
        'TITLE     Ar t=%10.5f step= %d\nCRYST1   30.000   30.000   30.000  90.00  90.00  90.00 P 1\n' % (i, i) +
        ''.join('ATOM  %5d AR    AR     1    %8.3f%8.3f%8.3f  1.00  0.00          Ar\n' % (a % 99999, i % 30, a % 30, 1)
                for a in range(atoms)) + 'TER\nENDMDL\n' for i in range(first, last))


def numbers(path):
    return [int(n) for n in re.findall(r'^ECCE-TRAJ frame (\d+)', path.read_text(), re.M)]


def run_job(top, name, planned, atoms, parts, cap=None):
    folder = top / name
    folder.mkdir()
    (folder / 'gmx').write_text('#!/bin/sh\nfor a; do last=$a; done\ncp ecce_traj_new.xtc "$last"\n')
    (folder / 'gmx').chmod(0o755)
    (folder / 'mdout.mdp').write_text('nsteps = %d\nnstxout-compressed       = 10\n' % (10 * (planned - 1)))
    (folder / 'topol.tpr').write_text('x')
    text = function()
    if cap:
        text = text.replace('cap=20000000', 'cap=%d' % cap)
    seen, before = [], b''
    for n in parts:
        (folder / 'traj.xtc').write_text(pdb(0, n, atoms))
        # A shell of its own each time: nothing but the files carries over.
        subprocess.run(['sh', '-c', 'gmx=./gmx\n' + text + 'live=ecce-live-traj.new\necceTraj'],
                       cwd=folder, capture_output=True)
        now = (folder / 'ecce-live-traj.txt').read_bytes()
        seen.append((now.startswith(before), len(numbers(folder / 'ecce-live-traj.txt'))))
        before = now
    (folder / 'traj.xtc').write_text(pdb(0, planned, atoms))
    subprocess.run(['sh', '-c', 'gmx=./gmx\n' + text + 'ecceTraj'], cwd=folder, capture_output=True)
    check((folder / 'ecce-live-traj.txt').read_bytes() == before, name + ': the last call adds nothing')
    check(all(grew for grew, _ in seen), '%s: only added to, %s frames' % (name, [n for _, n in seen]))
    return folder, numbers(folder / 'ecce-live-traj.txt'), numbers(folder / 'ecce-parse-traj.txt'), seen


def script(name, key, data):
    done = subprocess.run([sys.executable, str(PARSERS / name), str(key), '', ''], input=data, capture_output=True)
    check(done.returncode == 0, '%s ran %s' % (name, done.stderr.decode()[-200:]))
    return done.stdout


def main():
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as tmp:
        top = Path(tmp)
        folder, live, end, _ = run_job(top, 'short', 20, 3, (4, 4, 11, 19))
        check(live == list(range(1, 20)) and end == list(range(1, 21)), 'short: every frame, once')
        _, live2, end2, _ = run_job(top, 'long', 1000, 2, (150, 151, 700, 999))
        check(live2 == [n for n in end2 if n < 1000], 'long: the frames the end keeps (%d)' % len(live2))
        big, live3, _, _ = run_job(top, 'big', 50, 400, (10, 30, 49), cap=100000)
        check(3 <= len(live3) <= 12 and live3[-1] > 35 and (big / 'ecce-live-traj.txt').stat().st_size <= 100000,
              'big: spread over the run within the size: %s' % live3)
        _, none, _, _ = run_job(top, 'huge', 5, 400, (4,), cap=1000)
        check(none == [], 'huge: a frame over the size is not sent')

        data = (folder / 'ecce-live-traj.txt').read_bytes()
        whole = script('gromacs.geomtrace', top, data)
        lines = data.splitlines(True)
        for step in (1, 7, 40):
            key = top / ('key%d' % step)
            key.mkdir()
            for again in ('first', 'monitor started again'):
                out, off = b'', 0
                for i in range(0, len(lines), step):
                    part = b''.join(lines[i:i + step])
                    out += script('gromacs.livetrace', key, b'#ECCE-FOLLOW ecce-live-traj.txt %d\n' % off + part)
                    off += len(part)
                check(out == whole, '%d lines at a time, %s: the same records' % (step, again))

        # A code pack has these two in its own folder, live_frames.py stays in the install.
        pack = top / 'pack'
        pack.mkdir()
        for name in ('gromacs.livetrace', 'gromacs.geomtrace'):
            (pack / name).write_text((PARSERS / name).read_text())
        parsers = top / 'install'
        parsers.mkdir()
        for name in ('live_frames.py', 'xtb_parse.py'):
            (parsers / name).write_text((PARSERS / name).read_text())
        done = subprocess.run([sys.executable, str(pack / 'gromacs.livetrace'), str(top), '', ''],
                              input=b'#ECCE-FOLLOW ecce-live-traj.txt 0\n' + data, capture_output=True,
                              env=dict(os.environ, PYTHONPATH=str(parsers)))
        check(done.stdout == whole, 'from a code pack: the same records %s' % done.stderr.decode()[-300:])
    print('%d failures' % len(failures))
    return bool(failures)


sys.exit(main())
