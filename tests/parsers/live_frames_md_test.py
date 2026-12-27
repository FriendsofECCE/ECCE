#!/usr/bin/env python3
"""The frames of running LAMMPS and ECCE-MD jobs (#752), without either program.

gensub's own job script runs fake_md.py. While that waits, ecce-live-traj.txt
must have the whole frames so far; it only grows, and within 100 frames it has
at last what the file made at the end has. <code>.livetrace gets it in pieces
cut at any line and must give the records <code>.geomtrace gives of the whole,
with an atom that crosses the box several times on the way.
"""
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PARSERS = REPO / 'scripts/parsers'
sys.path[:0] = [str(REPO / 'tests/lammps'), str(REPO / 'tests/md')]
import ecce_input_test as md  # noqa: E402
import systems  # noqa: E402

LIVE, END = 'ecce-live-traj.txt', 'ecce-parse-traj.txt'
failures = []


def check(ok, what, detail=''):
    print(('ok   ' if ok else 'FAIL ') + what + ('' if ok else ': %s' % (detail,)))
    if not ok:
        failures.append(what)
    return ok


def deck(code, folder, frames):
    atoms, cell = systems.fcc(['Ar'], 10.0, 2)
    if code == 'lammps':
        text, err = systems.deck(folder, atoms, cell, md.MD, LJParameters='Ar 0.238 3.405', Cutoff=7.0, Ensemble='NVE',
                                 Temperature=60, Steps=100 * (frames - 1), FrameEvery=100)
    else:
        text, err = md.deck(folder, atoms, cell, md.MD, Ensemble='NVE', Temperature=60, Cutoff=7, TimeStep=2,
                            Steps=100 * (frames - 1), FrameEvery=100, StageMinimise=0, StageEquilibrate=0)
    if text is None:
        sys.exit(err)


def run(top, code, frames, stops, limit=None):
    """(folder, [live text at each stop])"""
    folder = top / ('%s-%d%s' % (code, frames, '-small' if limit else ''))
    deck(code, folder, frames)
    names = ('lammps.lmpin', 'lammps.lmpout') if code == 'lammps' else ('eccemd.mdin', 'eccemd.mdout')
    (folder / 'stops').write_text(' '.join(map(str, stops)))
    fake = folder / 'program'
    fake.write_text('#!/bin/sh\nexec %s %s %s %s "$@"\n' % (sys.executable, HERE / 'fake_md.py', folder,
                                                           'lmp' if code == 'lammps' else 'ecce-md'))
    fake.chmod(0o755)
    (folder / 'user/.ECCE').mkdir(parents=True)
    #  The append of new frames made slow, as on a busy machine: the state the
    #  test waits for must not name frames the live file does not have yet.
    slow = folder / 'slow'
    slow.mkdir()
    (slow / 'cat').write_text('#!/bin/sh\n[ "$1" != ecce-live-traj.new ] || sleep 1\nexec /bin/cat "$@"\n')
    (slow / 'cat').chmod(0o755)
    env = dict(os.environ, ECCE_HOME=str(REPO), HOME=str(folder / 'user'), ECCE_REALUSERHOME=str(folder / 'user'),
               ECCE_LAMMPS=str(fake), ECCE_ECCEMD=str(fake), ECCE_LIVE_SECONDS='0.2',
               PATH=str(slow) + os.pathsep + os.environ['PATH'])
    (folder / 'user/.ECCE/CONFIG.localhost').write_text('LAMMPS: %s\n' % fake)
    made = subprocess.run([sys.executable, str(REPO / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell', '-c',
                           'LAMMPS' if code == 'lammps' else 'ECCE-MD', '-r', str(folder), '-i', names[0], '-o', names[1],
                           '-f', 'submit__md', '-n', '1'], cwd=str(folder), env=env, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, universal_newlines=True)
    if not (folder / 'submit__md').exists():
        sys.exit(made.stdout)
    if limit:
        script = (folder / 'submit__md').read_text()
        assert 'limit = 10000000' in script
        (folder / 'submit__md').write_text(script.replace('limit = 10000000', 'limit = %d' % limit))
    job = subprocess.Popen(['sh', 'submit__md'], cwd=str(folder), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    seen = []
    for n in stops:
        #  Frames 0 .. n-1 are whole; the state names them once they were added.
        until, state = time.time() + 60, folder / 'ecce-live-traj.state'
        while time.time() < until and not (state.exists() and state.read_text().split()[1:2] == [str(n)]):
            time.sleep(0.05)
        time.sleep(0.3)
        seen.append((folder / LIVE).read_bytes() if (folder / LIVE).exists() else b'')
        (folder / ('go.%d' % n)).write_text('')
    out = job.communicate(timeout=120)[0].decode()
    check('Final exit status = 0' in out + (folder / names[1]).read_text(), folder.name + ': the job ended well', out[-500:])
    live = (folder / LIVE).read_bytes()
    check(all(b.startswith(a) for a, b in zip(seen, seen[1:] + [live])), folder.name + ': only added to')
    check(not list(folder.glob('ecce-live-traj.state')) + list(folder.glob('ecce-live-traj.new')) + list(folder.glob('ecce-live-traj.next')),
          folder.name + ': no working files are left')
    return folder, seen


def script(name, key, data):
    done = subprocess.run([sys.executable, str(PARSERS / name), str(key), '', ''], input=data, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE)
    if done.returncode or done.stderr:
        check(False, name + ' ran', done.stderr.decode()[-500:])
    return done.stdout


def whole(text):
    return text.count(b'ECCE-TRAJ end\n')


def main():
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as tmp:
        for code in ('lammps', 'eccemd'):
            trace, livetrace = code + '.geomtrace', code + '.livetrace'
            folder, seen = run(Path(tmp), code, 30, (1, 2, 17, 29))
            check([whole(t) for t in seen] == [1, 2, 17, 29], code + ': every whole frame so far', [whole(t) for t in seen])
            end = script(trace, '.', (folder / END).read_bytes())
            data = seen[-1]
            check(end.count(b'key: GEOMTRACE') == 30, code + ': 30 frames at the end')
            check(end.count(b'key: FRAMETIME') == 30, code + ': each with its time')
            lines = data.splitlines(True)
            for step in (13, 200, len(lines)):
                key = folder / ('key%d' % step)
                key.mkdir()
                for again in ('first', 'monitor started again'):
                    out, off = b'', 0
                    for i in range(0, len(lines), step):
                        part = b''.join(lines[i:i + step])
                        out += script(livetrace, key, b'#ECCE-FOLLOW %s %d\n' % (LIVE.encode(), off) + part)
                        off += len(part)
                    check(out.count(b'key: GEOMTRACE') == 29 and end.startswith(out),
                          '%s: %d lines at a time, %s: the records of the end' % (code, step, again))
            check(script(livetrace, folder / 'key13', b'#ECCE-FOLLOW %s %d\nlost\n' % (LIVE.encode(), 10 ** 9)) == b'',
                  code + ': nothing after a gap')

            folder, seen = run(Path(tmp), code, 401, (150, 390))
            kept = script(trace, '.', (folder / END).read_bytes()).split(b'key: GEOMTRACE')
            live = script(livetrace, folder, b'#ECCE-FOLLOW %s 0\n' % LIVE.encode() + seen[-1]).split(b'key: GEOMTRACE')
            check(len(live) == 99 and live[:-1] == kept[:98], code + ': of a long run the frames the end keeps', len(live))

            folder, seen = run(Path(tmp), code, 60, (59,), limit=20000)
            check(5 <= whole(seen[0]) <= 30 and len(seen[0]) < 21000, code + ': fewer frames within the size', whole(seen[0]))
    print('%d failures' % len(failures))
    return bool(failures)


sys.exit(main())
