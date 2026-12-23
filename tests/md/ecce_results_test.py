#!/usr/bin/env python3
"""What ECCE reads from an ecce-md run (#1181).

    tests/md/ecce_results_test.py [--program ecce-md [--update]]

The output and the frames of five short runs (ecce_results/, remade with
--update), and with --program fresh runs through gensub's job script, go through
eccemd.desc and its parser scripts: the numbers against the table in the output,
the frames against the structure the input was made from, and the snapshots the
real monitor makes for the Progress box.
"""
import argparse
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from ecce_input_test import (CUBE, ETHANE, MD, METHANE, METHANOL, MIN, PARSERS, PROPANE, REPO, WATER, Checker,    # noqa: E402
                             deck, fcc, lattice, moved)
sys.path.insert(0, str(REPO / 'tests' / 'parsers'))
import eccejobmonitor_sim as sim                                    # noqa: E402
from eccemd_molecules import distance, neighbours                   # noqa: E402

check = Checker()
KEPT = HERE / 'ecce_results'
FRAMES = 'ecce-parse-traj.txt'
R = 0.0083144626
ARGON = (fcc(['Ar'], 5.4, 2), MD, dict(Ensemble='NVE', Temperature=40, TimeStep=5, Steps=200, ThermoEvery=50,
                                       FrameEvery=50, Cutoff=5, StageEquilibrate=0))
# name -> (structure, run type, settings)
RUNS = {
    'argon-nve': ARGON,
    'water-npt': ((WATER, None), MD, dict(Ensemble='NPT', Pressure=2000, Copies=64, Cutoff=6, Steps=300, ThermoEvery=50,
                                          FrameEvery=100, StageEquilibrate=0)),
    # Cells at the faces: the molecules there are cut.
    'minimise': (lattice(METHANOL, 5, 3), MIN, dict(ForceTolerance=20, Cutoff=7)),
    'stopped': ARGON[:2] + (dict(ARGON[2], Steps=100000000, ThermoEvery=200000, FrameEvery=200000),),
    'restarted': ARGON[:2] + (dict(ARGON[2], Steps=100),),
    # 100 steps of NVT, then 100 of NVE.
    'equilibrated': ARGON[:2] + (dict(ARGON[2], Steps=100, StageEquilibrate=1, EquilibrationSteps=100),),
}


def job(top, name, program):
    """A run through the job script; its folder holds the files after."""
    (atoms, cell), runtype, settings = RUNS[name]
    folder = top / name
    text, err = deck(folder, atoms, cell, runtype, **settings)
    if not check(text is not None, name + ': input', err):
        return False
    if name == 'stopped':
        cut = folder / 'cut.sh'
        cut.write_text('#!/bin/sh\nexec timeout -s KILL 3 "%s" "$@"\n' % program)
        cut.chmod(0o755)
        program = cut
    if name == 'restarted':
        shutil.copy(str(top / 'argon-nve/eccemd.rst'), str(folder / 'before.rst'))
        (folder / 'eccemd.mdin').write_text(text + 'read_restart before.rst\n')
    user = folder / 'user'
    (user / '.ECCE').mkdir(parents=True)
    env = dict(os.environ, ECCE_HOME=str(REPO), HOME=str(user), ECCE_REALUSERHOME=str(user), ECCE_ECCEMD=str(program))
    said = ''
    for argv in ([sys.executable, str(REPO / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell', '-c', 'ECCE-MD',
                  '-r', str(folder), '-i', 'eccemd.mdin', '-o', 'eccemd.mdout', '-f', 'submit__md', '-n', '1'],
                 ['sh', 'submit__md']):
        said += subprocess.run(argv, cwd=str(folder), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               universal_newlines=True, timeout=250).stdout
    log = said + (folder / 'eccemd.mdout').read_text()
    state = re.search(r'Final exit status = (\S+)', log)
    return check(state and (state.group(1) == '0') == (name != 'stopped'), '%s: the job script ran it, state %s' % (
        name, state and state.group(1)), log[-3000:])


def geomtrace(text):
    done = subprocess.run([sys.executable, str(PARSERS / 'eccemd.geomtrace')], input=text, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, universal_newlines=True)
    out = {}
    for record in sim.parse_parser_output(done.stdout):
        part = record['sections']
        rows = [[float(x) for x in row.split()] for row in part['values']]
        out.setdefault(record['key'], []).append((rows, ' '.join(part.get('rowlabels', [])).split()))
    return out, done.stderr


def properties(folder, runtype):
    """{key: ([value of each record], unit)} of everything but the frames."""
    desc = sim.read_desc(str(PARSERS / 'eccemd.desc'))
    replay = sim.replay(desc, str(folder / 'eccemd.mdout'))
    found = {}
    for entry in desc.table.values():
        if 'file' in entry.rules:
            check((entry.rules['file'], entry.script) in ((FRAMES, 'eccemd.geomtrace'), ('ecce-parse-md.txt', 'gromacs.md'),
                                                         ('ecce-live-traj.txt', 'eccemd.livetrace')),
                  folder.name + ': the files the job script makes are read')
            continue
        for block in replay.delivered_for(entry):
            out, err, rc = sim.run_parser(str(PARSERS), entry, block, ('.', runtype, 'FF', 'BuiltIn', '0'), str(folder))
            if rc or err:
                check(False, '%s ran cleanly' % entry.script, err or rc)
            for record in sim.parse_parser_output(out):
                part = record['sections']
                values = found.setdefault(record['key'], ([], ' '.join(part.get('units', []))))[0]
                values += [float(x) for row in part['values'] for x in row.split()]
    return found


def rows(text):
    """The table of the output, a dictionary a row."""
    names, out = None, []
    for line in text.splitlines():
        words = line.split()
        if words[:2] in (['step', 'time'], ['step', 'potential']):
            names = words
        elif names and words[:1] != ['production']:
            if len(words) != len(names):
                break
            out.append(dict(zip(names, [float(w) for w in words])))
    return out


def close(a, b, tolerance=1e-7):
    return len(a) == len(b) and all(abs(x - y) <= tolerance * max(1.0, abs(y)) for x, y in zip(a, b))


def verify(folder, name):
    (atoms, cell), runtype, settings = RUNS[name]
    text = (folder / 'eccemd.mdout').read_text()
    table, found = rows(text), properties(folder, runtype)

    def same(key, column, unit, factor=1.0):
        got, label = found.get(key, ([], ''))
        return check(close(got, [factor * r[column] for r in table]) and label == unit, '%s: %s, %d rows' % (name, key, len(table)),
                     (got[:3], label, table[:2]))
    copies = settings.get('Copies', 1)
    n = len(atoms) * copies
    for key in ('TE', 'TEVEC'):
        same(key, 'total' if runtype == MD else 'potential', 'kJoule/Mole')
    same('MDPEVEC', 'potential', 'kJoule/Mole')
    if runtype == MD:
        for key, column, unit in (('MDKEVEC', 'kinetic', 'kJoule/Mole'), ('TEMPVEC', 'temperature', 'Kelvin'),
                                  ('PRESSVEC', 'pressure', 'Bar'), ('TIMEVEC', 'time', 'ps')):
            same(key, column, unit)
        # Not from the program's words: 3/2 kT an atom, or 3 kT a rigid water.
        free = 3 * n - 3 if name != 'water-npt' else 6 * copies - 3
        check(close(found['MDKEVEC'][0], [free / 2 * R * t for t in found['TEMPVEC'][0]], 2e-5), name + ': kinetic energy and K agree')
        check('FMAX' not in found, name + ': no largest force')
    else:
        check(not {'MDKEVEC', 'TEMPVEC', 'TIMEVEC', 'PRESSVEC'} & set(found), name + ': no temperature, pressure or time')
        check(found['FMAX'][0] == [float(re.search(r'steps, largest force (\S+)', text).group(1))] and
              found['FMAX'][0][0] <= settings['ForceTolerance'], name + ': the largest force')
        check(table[-1]['step'] == int(re.search(r'converged after (\d+) steps', text).group(1)) and
              table[-1]['potential'] < table[0]['potential'], name + ': the last row is the result')
    check(('ETIME' in found) == (name != 'stopped'), name + ': the run time')
    if name == 'water-npt':
        same('MDVOLVEC', 'volume', 'nm^3')
        same('MDDENSVEC', 'density', 'kg/m^3', 1000)
        check(close([d * v for d, v in zip(found['MDDENSVEC'][0], found['MDVOLVEC'][0])], [64 * 18.0154 * 1.66053907] * len(table),
                    1e-4), name + ': density is mass over volume')
    else:
        check(not {'MDVOLVEC', 'MDDENSVEC'} & set(found), name + ': a constant volume is not stored')
    if name == 'equilibrated':
        check(found.get('MDPRODSTART') == ([0.5], 'ps') and [r['step'] for r in table] == [0, 50, 100, 150, 200],
              name + ': one time axis, production from 0.5 ps', found.get('MDPRODSTART'))
    else:
        check('MDPRODSTART' not in found, name + ': no start of production')
    if name == 'restarted':
        check([r['step'] for r in table] == [200, 250, 300] and found['TIMEVEC'][0][0] == 1.0, name + ': it goes on at step 200, 1 ps')
        check(close([table[0]['total']], [rows((KEPT / 'argon-nve/eccemd.mdout').read_text())[-1]['total']], 1e-4),
              name + ': with the energy the first run ended with')

    raw = (folder / FRAMES).read_text()
    times = [float(x) for x in re.findall(r', t= (\S+)', raw)]
    trace, err = geomtrace(raw)
    shown, cells = trace.get('GEOMTRACE', []), trace.get('LATTICEVEC', [])
    whole = len(times) - (name == 'stopped' and len(times) > len(shown))
    check(whole > 1 and len(shown) == len(cells) == whole and not err, '%s: %d frames, each with its box' % (name, whole), err)
    check(all(labels == ['%d-%s' % (i, s) for i, (s, _) in enumerate(atoms * copies, 1)] for _, labels in shown),
          name + ': the atoms are those of the structure, in its order')
    bonded = neighbours(atoms, [cell[k][k] for k in range(3)] if cell else None)
    lengths = [(i, j, distance(atoms[i][1], atoms[j][1], [cell[k][k] for k in range(3)] if cell else None))
               for i in range(len(atoms)) for j in bonded[i] if j < i]
    worst = max([abs(math.dist(x[c * len(atoms) + i], x[c * len(atoms) + j]) / d - 1)
                 for x, _ in shown for c in range(copies) for i, j, d in lengths] or [0])
    check(worst < 0.06, '%s: %d bonds are whole, within %.1f%%' % (name, copies * len(lengths), 100 * worst))
    if cell:
        far = max(math.dist(a, r) for a, (_, r) in zip(shown[0][0], atoms) ) if not lengths else \
            max(math.dist(shown[0][0][i], atoms[i][1]) for i in range(len(atoms)) if atoms[i][0] == 'C')
        check(far < 1.5, '%s: the first frame lies on the structure, %.2f A away at most' % (name, far))
        check(all(c == cells[0][0] for c, _ in cells) and close([cells[0][0][k][k] for k in range(3)],
                                                                [cell[k][k] for k in range(3)], 1e-4), name + ': its cell')
    if name == 'water-npt':
        volume = {r['time']: r['volume'] for r in table}
        check(close([c[0][0] * c[1][1] * c[2][2] / 1000 for c, _ in cells], [volume[t] for t in times], 1e-3) and
              cells[0][0] != cells[-1][0], name + ': the box of each frame has the volume of its row')


def synthetic():
    """Hydrogens and faces, where the answer is known."""
    # A turned molecule: the hydrogens turn with it.
    a, b = 0.7, 1.9

    def spin(r):
        x, y, z = r[0] * math.cos(a) - r[1] * math.sin(a), r[0] * math.sin(a) + r[1] * math.cos(a), r[2]
        return [x + 9, y * math.cos(b) - z * math.sin(b) + 9, y * math.sin(b) + z * math.cos(b) + 9]
    top = Path(tempfile.mkdtemp(prefix='eccemd-frames-'))
    try:
        from eccemd_molecules import recognise
        for name, atoms in (('methane', METHANE), ('ethane', ETHANE), ('propane', PROPANE), ('methanol', METHANOL)):
            two = moved(atoms, 2, 2, 2) + moved(atoms, 9, 9, 9)
            text, err = deck(top / name, two, CUBE, MD)
            site = [i for _, _, where in recognise(two, [20.0] * 3) for i in where]
            half = len(site) // 2
            place = [two[i][1] for i in site[:half]] + [spin(atoms[i - len(atoms)][1]) for i in site[half:]]
            gro = 'x, t= 0\n%d\n' % len(site) + ''.join('%5d%-5s%5s%5d%9.4f%9.4f%9.4f\n' % ((1, 'M', 'A', 1) + tuple(
                x / 10 for x in r)) for r in place) + '2 2 2\n'
            trace, err = geomtrace(text + '\nECCE-TRAJ\n' + gro)
            got = trace['GEOMTRACE'][0][0] if trace else []
            want = [r for _, r in two[:len(atoms)]]
            check(len(got) == len(two) and max(math.dist(x, y) for x, y in zip(got, want)) < 0.01,
                  name + ': hydrogens as the structure has them', err)
            got = got[len(atoms):]
            if half > 2:
                check(max(math.dist(x, spin(r)) for x, (_, r) in zip(got, atoms)) < 0.01, name + ': hydrogens turn with the molecule')
            else:
                worst = max(abs(math.dist(got[i], got[j]) - math.dist(atoms[i][1], atoms[j][1]))
                            for i in range(len(atoms)) for j in range(i))
                check(worst < 0.01, name + ': its shape is kept')
        text, _ = deck(top / 'ar', [('Ar', [9.5, 2, 2]), ('Ar', [5, 5, 5])], CUBE, MD)
        gro = ''.join('x, t= %d\n2\n%s2 2 2\n' % (t, ''.join('%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n' % (1, 'Ar', 'Ar', 1, x, .5, .5)
                                                               for x in (at, 1))) for t, at in enumerate((.95, 1.9, .1, .6, 1.9)))
        trace, _ = geomtrace(text + '\nECCE-TRAJ\n' + gro + 'x, t= 9\n2\n    1Ar')
        check([round(x[0][0], 2) for x, _ in trace['GEOMTRACE']] == [9.5, 19, 21, 6, -1],
              'an atom stays beyond a face until a quarter outside; a cut frame is left out', trace['GEOMTRACE'])
        trace, err = geomtrace(re.sub('(?m)^# ecce-.*\n', '', text) + '\nECCE-TRAJ\n' + gro)
        check(not trace and 'sites' in err, 'an input without the lines gives no frames and says so', err)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)


def thinned(top):
    """The part of the job script that chooses the frames."""
    import eccemd_job
    top.mkdir()
    (top / 'in').write_text('title x')
    for n, tail, want in ((250, '', 101), (101, '', 101), (3, 'x, t= 3\n1\n    1', 3), (0, 'x', 0)):
        (top / 'eccemd.gro').write_text(''.join('x, t= %d\n1\natom\nbox\n' % i for i in range(n)) + tail)
        done = subprocess.run(['sh', '-c', '(exit 7)\n' + eccemd_job.FRAMES.replace('@inFile@', 'in') +
                               '(exit "$mdStatus")'], cwd=str(top))
        text = (top / FRAMES).read_text()
        times = [int(x) for x in re.findall('t= (.*)', text)]
        check(done.returncode == 7 and text.startswith('title x\nECCE-TRAJ\n') and len(times) <= want and text.count('box') == len(times)
              and (times[0] == 0 and times[-1] == n - 1 if n else not times), '%d of %d frames, the first and the last' % (len(times), n),
              (done.returncode, times))


def progress(folder, words, never=None):
    """The snapshots the real monitor sends for a finished output."""
    work = tempfile.mkdtemp(prefix='monitor-', dir=str(folder))
    sys.path.insert(0, str(REPO / 'tests/progress'))
    import monitor_test
    keep, monitor_test.DESC = monitor_test.DESC, str(PARSERS / 'eccemd.desc')
    try:
        got = monitor_test.run(work, str(folder / 'eccemd.mdout'), 1)
    finally:
        monitor_test.DESC = keep
    text = '\n'.join(m for _, m in got if 'md ' in m or 'cg ' in m)
    check(all(w in text for w in words) and not (never and never in text), '%s: progress %s' % (folder.name, ', '.join(words)),
          text[-1500:])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--update', action='store_true')
    ap.add_argument('--program')
    args = ap.parse_args()
    top = Path(tempfile.mkdtemp(prefix='eccemd-results-'))
    try:
        if args.program:
            for name in RUNS:
                if job(top, name, os.path.abspath(args.program)) and args.update:
                    (KEPT / name).mkdir(parents=True, exist_ok=True)
                    text = (top / name / 'eccemd.mdout').read_text()
                    (KEPT / name / 'eccemd.mdout').write_text(text.split('-----ECCE Log')[0])
                    shutil.copy(str(top / name / FRAMES), str(KEPT / name))
                if name != 'stopped':
                    verify(top / name, name)
        kept = top / 'kept'
        shutil.copytree(str(KEPT), str(kept))
        for name in RUNS:
            verify(kept / name, name)
        progress(kept / 'argon-nve', ['md point=200/200', 'gmx-epot step=200', 'gmx-temp step=200', 'gmx-pres step=200', 'done=yes'])
        temps = [r['temperature'] for r in rows((kept / 'equilibrated/eccemd.mdout').read_text())]
        progress(kept / 'equilibrated', ['md point=200/200', 'done=yes', 'avg=%.2f' % (sum(temps[2:]) / 3)])
        progress(kept / 'restarted', ['md point=300/300', 'done=yes'])
        progress(kept / 'stopped', ['md point=', '/100000000', 'temp='], 'done=yes')
        progress(kept / 'minimise', ['cg point=', '/5000', 'gmx-fmax step=', '/20', 'converged=yes', 'done=yes'])
        synthetic()
        if os.name == 'posix':
            thinned(top / 'thin')
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
