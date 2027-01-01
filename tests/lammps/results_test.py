#!/usr/bin/env python3
"""What ECCE reads from a LAMMPS run (#1174, #1175).

    tests/lammps/results_test.py [--update]

The log and the thinned trajectory of three short runs (fixtures/, remade with
--update; and, with lmp, fresh runs through gensub's job script) are replayed
through lammps.desc and the parser scripts. Every property is compared with the
log itself, in the units ECCE labels it with; the frames with the dump; a
molecule never comes apart. The real monitor makes the Progress snapshots.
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
from systems import ARGON, PARSERS, REPO, Checker, deck, fcc, readPdb, repeat, thermo    # noqa: E402
sys.path.insert(0, str(REPO / 'tests' / 'parsers'))
import eccejobmonitor_sim as sim                                                        # noqa: E402

check = Checker()
MD, MIN = 'Molecular Dynamics', 'Geometry'
KAOLINITE = repeat(*readPdb(REPO / 'third_party/minff/unit_cells/Kaolinite_GII_0.0487.pdb'), n=(2, 1, 1))
# name -> (structure, run type, settings, kJ/mol, ps and bar per LAMMPS unit)
RUNS = {
    'npt': (fcc(['Ar'], 5.4, 2), MD, dict(LJParameters=ARGON, Cutoff=5.4, Ensemble='NPT', Temperature=60, TimeStep=4,
                                          Steps=600, ThermoEvery=20, FrameEvery=2), (4.184, 1e-3, 1.01325)),
    'clay-metal': (KAOLINITE, MD, dict(theory='ClayFF', Units='metal', Ensemble='NVE', Temperature=300, TimeStep=0.5,
                                       Steps=100, ThermoEvery=20, FrameEvery=20), (96.48533212, 1.0, 1.0)),
    'min': (fcc(['Ar'], 5.6, 2), MIN, dict(LJParameters=ARGON, Cutoff=5.4, RelaxCell=1, ThermoEvery=5, FrameEvery=5),
            (4.184, 1e-3, 1.01325)),
}


def job(folder, name):
    """A run through gensub's job script; the folder holds its files after."""
    (atoms, cell), runtype, settings, _ = RUNS[name]
    text, err = deck(folder, atoms, cell, runtype, **settings)
    if not check(text is not None, name + ': deck', err):
        return False
    user = folder / 'user'
    (user / '.ECCE').mkdir(parents=True)
    (user / '.ECCE/CONFIG.localhost').write_text('LAMMPS: %s\n' % shutil.which('lmp'))
    env = dict(os.environ, ECCE_HOME=str(REPO), HOME=str(user), ECCE_REALUSERHOME=str(user), OMP_NUM_THREADS='1')
    for argv in ([sys.executable, str(REPO / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell', '-c', 'LAMMPS',
                  '-r', str(folder), '-i', 'lammps.lmpin', '-o', 'lammps.lmpout', '-f', 'submit__lammps'],
                 ['sh', 'submit__lammps']):
        done = subprocess.run(argv, cwd=str(folder), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              universal_newlines=True, timeout=600)
    log = (folder / 'lammps.lmpout').read_text()
    return check('Final exit status = 0' in log, name + ': the job script ran it', log + done.stdout)


def properties(folder, runtype):
    """{key: [(size, values, unit) of each record]} as the job store gets them."""
    desc = sim.read_desc(str(PARSERS / 'lammps.desc'))
    replay = sim.replay(desc, str(folder / 'lammps.lmpout'))
    work = tempfile.mkdtemp(prefix='lammps-parse-', dir=str(folder))
    found = {}

    class Whole:
        text = ''
    for entry in desc.table.values():
        if 'file' not in entry.rules:
            blocks = replay.delivered_for(entry)
        else:
            whole = Whole()
            path = folder / entry.rules['file']
            whole.text = path.read_text() if path.exists() else ''
            blocks = [whole]
        for block in blocks:
            out, err, rc = sim.run_parser(str(PARSERS), entry, block, ('.', runtype, 'FF', 'LJ', '0'), work)
            if rc or err:
                check(False, '%s ran cleanly' % entry.script, err or rc)
            for record in sim.parse_parser_output(out):
                part = record['sections']
                values = [float(x) for row in part.get('values', []) for x in row.split()] \
                    if record['key'] != 'VERSION' else part['values']
                found.setdefault(record['key'], []).append((part.get('size', []), values, ' '.join(part.get('units', []))))
    return found


def elastic_force(top):
    """The largest force left by a minimisation with elastic constants is the
    relaxed structure's, not that of the last strained cell after it."""
    desc = sim.read_desc(str(PARSERS / 'lammps.desc'))
    log = top / 'elastic.lmpout'
    log.write_text('LAMMPS (4 Feb 2025)\nunits metal\nminimize 0 1e-08 1000 100000\n'
                   '  Force max component initial, final = 0.5 0.001\n# ecce-elastic 0K strain 0.001\n' +
                   'minimize 0 1e-10 1000 100000\n  Force max component initial, final = 0.2 0.0002\n' * 3)
    replay = sim.replay(desc, str(log))
    work = top / 'elastic'
    work.mkdir()
    blocks = sorted(((b.begin_line, e, b) for e in desc.table.values() if e.script and 'file' not in e.rules
                     for b in replay.delivered_for(e)), key=lambda t: t[0])
    forces = []
    for _, entry, block in blocks:      # in file order, as the monitor sends them
        out, err, rc = sim.run_parser(str(PARSERS), entry, block, ('.', MIN, 'FF', 'EAM', '0'), str(work))
        check(not rc and not err, '%s ran cleanly' % entry.script, err or rc)
        forces += [float(r['sections']['values'][0]) for r in sim.parse_parser_output(out) if r['key'] == 'FMAX']
    check(close(forces[-1:], [0.001 * 96.48533212 * 10]), 'elastic constants: the largest force of the relaxed cell',
          forces)


def frames(path):
    out = []
    for block in Path(path).read_text().split('ITEM: TIMESTEP\n')[1:]:
        rows = block.split('ITEM: ATOMS')[1].splitlines()
        names = rows[0].split()
        out.append((int(block.split('\n', 1)[0]), [dict(zip(names, r.split())) for r in rows[1:]]))
    return out


def close(a, b, tolerance=1e-7):
    return len(a) == len(b) and all(abs(x - y) <= tolerance * max(1.0, abs(y)) for x, y in zip(a, b))


def verify(folder, name, whole):
    (atoms, cell), runtype, settings, (energy, time, pressure) = RUNS[name]
    log = (folder / 'lammps.lmpout').read_text()
    rows = thermo(log)
    found = properties(folder, runtype)

    def series(key):
        return [v for _, values, _ in found.get(key, []) for v in values]

    def unit(key):
        return found.get(key, [(0, 0, '')])[0][2]
    check(found.get('VERSION') and found['VERSION'][0][1][0] in log.splitlines()[0], name + ': the release')
    check(close(series('TEVEC'), [r['TotEng'] * energy for r in rows]) and unit('TEVEC') == 'kJoule/Mole' and
          close(series('TE')[-1:], [rows[-1]['TotEng'] * energy]), name + ': total energy, %d rows' % len(rows),
          (series('TEVEC')[:3], rows[:3]))
    check(close(series('MDPEVEC'), [r['PotEng'] * energy for r in rows]), name + ': potential energy')
    check(close(series('PRESSVEC'), [r['Press'] * pressure for r in rows]) and unit('PRESSVEC') == 'Bar', name + ': pressure')
    if runtype == MD:
        check(close(series('MDKEVEC'), [r['KinEng'] * energy for r in rows]), name + ': kinetic energy')
        # Independent of LAMMPS' energy unit: 3/2 (N - 1) R T.
        n = len(atoms)
        check(close(series('MDKEVEC'), [1.5 * (n - 1) * 0.00831446262 * t for t in series('TEMPVEC')], 2e-5),
              name + ': the kinetic energy is 3/2 (N-1) R T in kJ/mol')
        check(close(series('TIMEVEC'), [r['Time'] * time for r in rows]) and unit('TIMEVEC') == 'ps' and
              abs(series('TIMEVEC')[-1] - settings['Steps'] * settings['TimeStep'] / 1000) < 1e-9, name + ': time in ps')
        mass = sum({'Ar': 39.948, 'Al': 26.9815386, 'Si': 28.0855, 'O': 15.9994, 'H': 1.00794}[s] for s, _ in atoms)
        check(close(series('MDDENSVEC'), [mass * 1.66053907 / v for v in series('MDVOLVEC')], 1e-5),
              name + ': density is mass over volume in kg/m^3')
    else:
        check(not {'MDKEVEC', 'TEMPVEC', 'TIMEVEC'} & set(found), name + ': no temperature or time for a minimisation')
        force = float(re.search(r'Force max component initial, final = \S+ (\S+)', log).group(1))
        check(close(series('FMAX'), [force * energy * 10]), name + ': the largest force')
    check(series('ETIME'), name + ': the run time')

    dump = frames(folder / 'ecce-parse-traj.txt')
    n = len(atoms)
    trace, cells = found.get('GEOMTRACE', []), found.get('LATTICEVEC', [])
    check(len(trace) == len(cells) == len(dump) and all(len(v) == 3 * n for _, v, _ in trace),
          name + ': %d frames of %d atoms, each with its cell' % (len(dump), n), (len(trace), len(cells)))
    if whole:
        full = frames(folder / 'lammps.lammpstrj')
        steps = [s for s, _ in dump]
        check(len(dump) <= 101 and steps[0] == full[0][0] and steps[-1] == full[-1][0] and len(set(steps)) == len(steps),
              name + ': %d of %d frames are read back, the first and the last among them' % (len(dump), len(full)))
    from lammps_data import Box
    box = Box(cell)
    start = [x for _, r in atoms for x in box.place(r)]
    check(close(trace[0][1], start, 1e-4), name + ': the first frame is the structure', (trace[0][1][:6], start[:6]))
    check(close(cells[0][1], [x for v in box.vectors for x in v], 1e-4), name + ': the first cell is its cell',
          (cells[0][1], box.vectors))
    last = [rows[-1][k] for k in ('Lx', 'Xy', 'Ly', 'Xz', 'Yz', 'Lz')]
    check(close([cells[-1][1][k] for k in (0, 3, 4, 6, 7, 8)], last, 1e-4), name + ': the last cell is the log\'s', cells[-1])
    # Bonded pairs stay together in every frame, whatever was moved back.
    bonds = [(i, j) for i in range(n) for j in range(i) if {atoms[i][0], atoms[j][0]} == {'O', 'H'} and
             math.dist(start[3 * i:3 * i + 3], start[3 * j:3 * j + 3]) < 1.2]
    worst = max([math.dist(v[3 * i:3 * i + 3], v[3 * j:3 * j + 3]) for _, v, _ in trace for i, j in bonds] or [0])
    check(worst < 1.4, name + ': %d O-H bonds are at most %.2f A long' % (len(bonds), worst))


def drift():
    """An atom and a molecule that leave the box come back whole."""
    text = ''
    for step, x in enumerate((9.5, 10.5, 13.0, 25.0)):
        text += ('ITEM: TIMESTEP\n%d\nITEM: NUMBER OF ATOMS\n3\nITEM: BOX BOUNDS pp pp pp\n1 11\n1 11\n1 11\n'
                 'ITEM: ATOMS id mol element xu yu zu\n1 0 Ar %f 2 2\n2 4 O %f 5 5\n3 4 H %f 5 5\n' % (step, x, x - .4, x + .6))
    done = subprocess.run([sys.executable, str(PARSERS / 'lammps.geomtrace')], input=text, stdout=subprocess.PIPE,
                          universal_newlines=True)
    trace = [[float(x) for row in r['sections']['values'] for x in row.split()]
             for r in sim.parse_parser_output(done.stdout) if r['key'] == 'GEOMTRACE']
    check(len(trace) == 4 and [round(t[0], 3) for t in trace] == [8.5, 9.5, 12.0, 4.0], 'an atom past the margin is brought back',
          trace)
    check(all(abs(t[6] - t[3] - 1.0) < 1e-6 for t in trace), 'its neighbour molecule stays whole', trace)


def progress(folder, words, final, never=''):
    """The snapshots the real monitor sends for a finished output."""
    work = tempfile.mkdtemp(prefix='monitor-', dir=str(folder))
    sys.path.insert(0, str(REPO / 'tests/progress'))
    import monitor_test
    keep = monitor_test.DESC
    monitor_test.DESC = str(PARSERS / 'lammps.desc')
    try:
        got = monitor_test.run(work, str(folder / 'lammps.lmpout'), 1)
    finally:
        monitor_test.DESC = keep
    text = '\n'.join(m for _, m in got if re.search('md |cg |gmx-temp ', m))
    check(all(w in text for w in words) and re.search(final, text) and not (never and never in text), 'progress: ' + ', '.join(words), text[-1200:])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--update', action='store_true')
    update = ap.parse_args().update
    sys.path.insert(0, str(PARSERS))
    top = Path(tempfile.mkdtemp(prefix='lammps-results-'))
    try:
        for name in RUNS:
            kept = HERE / 'fixtures' / name
            if update and job(top / name, name):
                kept.mkdir(exist_ok=True)
                log = (top / name / 'lammps.lmpout').read_text().split('-----ECCE Log')[0]
                (kept / 'lammps.lmpout').write_text(log)
                shutil.copy(str(top / name / 'ecce-parse-traj.txt'), str(kept))
                shutil.rmtree(str(top / name))
            shutil.copytree(str(kept), str(top / ('kept-' + name)))
            verify(top / ('kept-' + name), name, False)
        drift()
        elastic_force(top)
        progress(top / 'kept-npt', ['md point=600/600', 'gmx-temp step=600', 'temp='], r'done=yes')
        progress(top / 'kept-min', ['cg point=', '/5000', 'converged=yes'], r'done=yes', 'gmx-temp')
        if shutil.which('lmp'):
            for name in RUNS:
                if job(top / name, name):
                    verify(top / name, name, True)
        else:
            print('note  lmp is not installed: the stored runs only')
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
