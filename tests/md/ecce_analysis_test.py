#!/usr/bin/env python3
"""Analyses of an ecce-md run without GROMACS (#1181).

    tests/md/ecce_analysis_test.py [--program mdanalysis]

The trajectories are made here, so the answers are known: argon that diffuses
with a given D, rigid water that turns fast, both at a given temperature, in a
box that changes from frame to frame. What mdanalysis and ecce-gmxanalysis say
is compared with numpy, and with those answers. Without --program only the
parts that do not need it run.
"""
import argparse
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

try:
    import numpy as np
except ImportError:
    print('SKIP: no numpy')
    sys.exit(77)

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from ecce_input_test import PARSERS, REPO, Checker    # noqa: E402

check = Checker()
KB, AMU = 1.380649e-23, 1.66053906660e-27
AR, OW, HW = 39.948, 15.9994, 1.008
WATER = OW + 2 * HW


def maxwell(rng, shape, mass, t):
    """Velocities in nm/ps."""
    return rng.normal(0, math.sqrt(KB * t / (mass * AMU)) / 1000, shape)


def mean_speed(mass, t):
    return math.sqrt(8 * KB * t / (math.pi * mass * AMU))


def write_gro(path, names, frames, times, cut=False, images=None):
    """names: (molecule number, molecule, atom); frames: (x, v, box edge);
    images: the box lengths crossed, per frame, as ecce-md writes them."""
    with open(str(path), 'w') as h:
        for k, ((x, v, box), t) in enumerate(zip(frames, times)):
            h.write('test, t= %.6f\n%5d\n' % (t, len(names)))
            for i, (m, kind, atom) in enumerate(names):
                h.write('%5d%-5s%5s%5d' % (m, kind, atom, i + 1) + '%9.4f%9.4f%9.4f' % tuple(x[i]) +
                        '%9.5f%9.5f%9.5f' % tuple(v[i]) +
                        (' %d %d %d\n' % tuple(images[k][i]) if images is not None else '\n'))
            h.write('%10.5f%10.5f%10.5f\n' % (box, box, box))
        if cut:     # a run stopped while it wrote
            h.write('test, t= 9999.0\n%5d\n    1Ar      Ar    1   0.1' % len(names))


def write_input(path, ensemble, t, lines):
    path.write_text('title test\nruntype md\nensemble %s\ntemperature %g\ntrajectory eccemd.gro\n%s\n' % (
        ensemble, t, '\n'.join('# ecce-' + s for s in lines)))


def argon(folder, d, t=120.0, frames=80, n=125, ensemble='nvt', drift=0.0):
    """Molecules that diffuse with D nm2/ps (or fly at `drift` of their speed);
    the last frame comes early and one more is cut."""
    rng = np.random.default_rng(1181)
    boxes = 2.2 + 0.02 * np.sin(np.arange(frames + 1))
    v = maxwell(rng, (frames + 1, n, 3), AR, t)
    v -= v.mean(axis=1, keepdims=True)
    step = rng.normal(0, math.sqrt(2 * d), (frames, n, 3)) if d else np.repeat(v[:1] * drift, frames, 0)
    x = [rng.random((n, 3)) * boxes[0]]
    for k in range(frames):
        x.append((x[-1] + step[k]) % boxes[k + 1])
    travelled = np.concatenate([np.zeros((1, n, 3)), np.cumsum(step, axis=0)])
    folder.mkdir(parents=True)
    names = [(i + 1, 'Ar', 'Ar') for i in range(n)]
    write_gro(folder / 'eccemd.gro', names, list(zip(x, v, boxes)), list(range(frames)) + [frames - 0.5], cut=True)
    write_input(folder / 'eccemd.mdin', ensemble, t, ['copies %d' % n, 'atom Ar Ar 0 0', 'type Ar 39.948 Ar'])
    return np.array(x), v, boxes, travelled


NE = 20.1797
NE_D = 0.4944       # nm2/ps: kT/m x 4 ps


def neon(folder, interval, frames, images=False, n=125, edge=8.0, t=300.0, memory=4.0):
    """A gas whose velocities forget themselves in `memory` ps (Ornstein-Uhlenbeck),
    so that D = kT/m x memory; its path, saved every `interval` ps."""
    rng = np.random.default_rng(1485)
    small = 0.25
    every = int(round(interval / small))
    keep = math.exp(-small / memory)
    v = maxwell(rng, (n, 3), NE, t)
    x = rng.random((n, 3)) * edge
    path, speeds = [x], [v]
    for k in range(1, every * (frames - 1) + 1):
        new = keep * v + math.sqrt(1 - keep ** 2) * maxwell(rng, (n, 3), NE, t)
        x = x + small * (v + new) / 2
        v = new
        if k % every == 0:
            path.append(x)
            speeds.append(v)
    path = np.array(path)
    folder.mkdir(parents=True)
    write_gro(folder / 'eccemd.gro', [(i + 1, 'Ne', 'Ne') for i in range(n)],
              [(p % edge, w, edge) for p, w in zip(path, speeds)], interval * np.arange(frames),
              images=np.floor(path / edge).astype(int) if images else None)
    write_input(folder / 'eccemd.mdin', 'nvt', t, ['copies %d' % n, 'atom Ne Ne 0 0', 'type Ne %g Ne' % NE])
    return path


def water(folder, t=300.0, frames=40, n=60):
    """Rigid molecules, turned anew each frame, atoms wrapped one by one."""
    rng = np.random.default_rng(1182)
    flat = np.array([[0, 0, 0], [0.1, 0, 0], [-0.03334, 0.09428, 0]])
    flat -= (flat * np.array([[OW], [HW], [HW]])).sum(0) / WATER
    boxes = 1.24 + 0.01 * np.cos(np.arange(frames))
    xs, vs, centres = [], [], []
    for k in range(frames):
        q, r = np.linalg.qr(rng.normal(size=(n, 3, 3)))
        arms = np.einsum('mij,aj->mai', q, flat)
        spin = rng.normal(0, 15, (n, 1, 3))         # faster than at 300 K: only the centres are thermal
        v = maxwell(rng, (n, 3), WATER, t)
        x = rng.random((n, 1, 3)) * boxes[k] + arms
        xs.append((x % boxes[k]).reshape(-1, 3))
        vs.append((v[:, None] + np.cross(np.broadcast_to(spin, arms.shape), arms)).reshape(-1, 3))
        centres.append(v)
    folder.mkdir(parents=True)
    names = [(m + 1, 'water', a) for m in range(n) for a in ('OW', 'HW', 'HW')]
    write_gro(folder / 'eccemd.gro', names, list(zip(xs, vs, boxes)), range(frames))
    write_input(folder / 'eccemd.mdin', 'npt', t, ['copies %d' % n, 'atom O water 0 0', 'atom H water 0 1',
                                                   'atom H water 0 2', 'type OW 15.9994 O', 'type HW 1.008 H'])
    return np.array(xs), np.array(vs), np.array(centres), boxes


def pair_counts(xs, boxes, bin, nr):
    """Ordered pairs in the bins centred on 0, bin, 2 bin..., by all 27 images."""
    images = np.array([[i, j, k] for i in (-1, 0, 1) for j in (-1, 0, 1) for k in (-1, 0, 1)])
    edges = np.concatenate([[0], (np.arange(nr + 1) + 0.5) * bin])
    total = np.zeros(nr + 1)
    for x, box in zip(xs, boxes):
        x = np.round(x, 4)
        d = x[None] - x[:, None]
        r = np.sqrt((((d[..., None, :] + images * round(box, 5)) ** 2).sum(-1)).min(-1))
        total += np.histogram(r[~np.eye(len(x), dtype=bool)], edges)[0]
    return total, 4 / 3 * math.pi * (edges[1:] ** 3 - edges[:-1] ** 3)


def msd(travelled, lags):
    return np.array([((travelled[k:] - travelled[:-k]) ** 2).sum(-1).mean() for k in lags])


def tool(program, folder, *args):
    env = dict(os.environ, ECCE_MDANALYSIS=str(program or 'none'))
    done = subprocess.run([sys.executable, str(REPO / 'scripts/ecce_gmxanalysis.py'), str(folder), *args, '--json'],
                          env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    try:
        return json.loads(done.stdout.splitlines()[-1])
    except (ValueError, IndexError):
        return {'error': done.stdout + done.stderr}


def panels(program, folder):
    """What mdanalysis prints, and its records as {kind: [fields]}."""
    out = folder / 'ecce-parse-md.txt'
    done = subprocess.run([str(program), '--eccemd', str(folder / 'eccemd.mdin'), '--traj', str(folder / 'eccemd.gro'),
                           '--out', str(out)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    check(done.returncode == 0, folder.name + ': mdanalysis ran', done.stdout)
    records = {}
    for line in out.read_text().splitlines() if out.exists() else []:
        kind, record = line.split()
        records.setdefault(kind, []).append(record.split(';'))
    return done.stdout, records


def numbers(text):
    return np.array([float(x) for x in text.split(',')])


def near(a, b, relative):
    a, b = np.asarray(a, float), np.asarray(b, float)
    return a.shape == b.shape and bool(np.all(np.abs(a - b) <= relative * np.maximum(np.abs(b), 1e-12)))


def check_rdf(program, folder, spec, xs, boxes, name):
    bin = 0.0203
    res = tool(program, folder, 'rdf', '--ref', spec, '--sel', spec, '--bin', str(bin))
    if not check(not res.get('error'), name + ': g(r) computed', res.get('error')):
        return
    g, cn = (np.array(s['values']) for s in res['series'])
    n, frames = xs.shape[1], len(xs)
    counts, shells = pair_counts(xs, boxes, bin, len(g) - 1)
    check(len(g) == int(min(boxes) / 2 / bin) + 1, name + ': g(r) goes to half the smallest box')
    density = n * np.mean(1 / np.round(boxes, 5) ** 3)
    got = g * density * shells * n * frames
    #  A pair counts twice; one on the edge of two bins may round either way.
    check(np.all(np.abs(got - counts) < 2.01 + 1e-6 * counts), name + ': the pairs in every bin are numpy\'s',
          (got[:20], counts[:20]))
    inner = cn[1:] * n * frames
    lower = np.cumsum(counts)[:-1]      # cn(r) counts to the middle of its bin
    check(np.all(inner >= lower - 1) and np.all(inner <= lower + counts[1:] + 1), name + ': so is the coordination number')
    check(abs(np.average(g[1:], weights=shells[1:]) - (n - 1) / n) < 0.02, name + ': points at random have g(r) = 1 - 1/N',
          np.average(g[1:], weights=shells[1:]))


def test_argon(program, top):
    d, t = 0.005, 120.0
    x, v, boxes, travelled = argon(top / 'argon', d, t)
    even = travelled[:-1]
    lags = np.arange(10, 41)
    check(abs(np.polyfit(lags, msd(even, lags), 1)[0] / 6 / d - 1) < 0.15, 'argon: the trajectory diffuses with the D asked for',
          np.polyfit(lags, msd(even, lags), 1)[0] / 6)
    if not program:
        return
    said, records = panels(program, top / 'argon')
    r = records['ECCE-MDMSD'][0]
    times, values = numbers(r[2]), numbers(r[3])
    check(r[:2] == ['Ar', '125'] and times[-1] == 40 and near(values, msd(even, times.astype(int)), 2e-3),
          'argon: the MSD is that of the steps, over the faces and a changing box', (r[:2], times[-1], values[-3:]))
    fit = times >= 10
    want = np.polyfit(times[fit], msd(even, times[fit].astype(int)), 1)[0] / 6 * 1000
    got = float(re.search(r'D = (\S+) x 1e-5', said).group(1))
    check(near(got, want, 2e-3), 'argon: D is numpy\'s, %.1f against %.1f e-5 cm2/s' % (got, want))
    check('warning' not in said, 'argon: nothing to warn of', said)
    s = records['ECCE-MDSPEED'][0]
    speed = 1000 * np.linalg.norm(v, axis=-1).ravel()
    check(near([float(s[4]), float(s[5])], [speed.mean(), math.sqrt((speed ** 2).mean())], 1e-4),
          'argon: mean and rms speed are numpy\'s')
    check(abs(float(s[4]) / mean_speed(AR, t) - 1) < 0.02, 'argon: and those of Maxwell and Boltzmann')
    check_rdf(program, top / 'argon', 'element:Ar', x, boxes, 'argon')
    # Production from 30 ps; the last frame, at 79.5 ps, stays.
    (top / 'argon/eccemd.mdout').write_text('averages from step 15000, 30.000000 ps\n\nstep time\n')
    check_rdf(program, top / 'argon', 'element:Ar', x[30:], boxes[30:], 'argon, equilibrated')
    for begin, frames in (((), 51), (('--begin', '0'), 81), (('--begin', '40'), 41)):
        res = tool(program, top / 'argon', 'density', '--group', 'element:Ar', *begin)
        said = ' '.join(res.get('notes') or [])
        check('%d frames from' % frames in said and ('equilibration' in said) == (not begin),
              'argon, equilibrated: %d frames in the density' % frames, res.get('error') or said)


def test_water(program, top):
    t = 300.0
    x, v, centres, boxes = water(top / 'water', t)
    atoms = 1000 * np.linalg.norm(v[:, 1::3], axis=-1)
    check(atoms.mean() > 1.1 * mean_speed(WATER, t), 'water: the hydrogens are faster than their molecules')
    group = tool(program, top / 'water', 'groups')
    check(not group.get('error') and group['groups']['molecules'] == [{'name': 'water', 'atoms': 180}] and
          {e['name']: e['atoms'] for e in group['groups']['elements']} == {'O': 60, 'H': 120}, 'water: its groups', group)
    if not program:
        return
    said, records = panels(program, top / 'water')
    speed = 1000 * np.linalg.norm(centres, axis=-1).ravel()
    s = records['ECCE-MDSPEED'][0]
    check(len(records['ECCE-MDSPEED']) == 1 and s[0] == 'water' and near(float(s[1]), WATER, 1e-5) and float(s[2]) == t,
          'water: one curve, of the whole molecule', s[:3])
    check(near([float(s[4]), float(s[5])], [speed.mean(), math.sqrt((speed ** 2).mean())], 1e-4),
          'water: mean and rms speed are those of the centres of mass', (s[4:6], speed.mean()))
    check(abs(float(s[4]) / mean_speed(WATER, t) - 1) < 0.03, 'water: and those of Maxwell and Boltzmann')
    density, top_speed = numbers(s[7]), float(s[3])
    counts = np.histogram(speed, len(density), (0, top_speed))[0]
    check(np.all(np.abs(density * len(speed) * top_speed / len(density) - counts) < 1.01), 'water: the distribution is numpy\'s')
    check_rdf(program, top / 'water', 'element:O', x[:, ::3], boxes, 'water O-O')

    weight = np.tile([OW, HW, HW], 60) * 1.66053906660
    rounded = np.round(boxes, 5)
    want = np.zeros(10)
    for f, box in zip(np.round(x, 4), rounded):
        want += np.histogram((f[:, 0] / box) % 1, 10, (0, 1), weights=weight)[0] * 10 / box ** 3 / len(x)
    res = tool(program, top / 'water', 'density', '--group', 'all', '--axis', 'x', '--slices', '10', '--dens', 'mass')
    got = np.array(res['series'][0]['values']) if res.get('series') else np.zeros(1)
    check(near(got, want, 5e-3), 'water: the density along x is numpy\'s, in the box of each frame', (res.get('error'), got, want))
    check(near(got.mean(), (60 * WATER * 1.66053906660 / rounded ** 3).mean(), 1e-6), 'water: its mean is mass over volume')


def test_temperature_and_warnings(program, top):
    if not program:
        return
    x, v, boxes, travelled = argon(top / 'nve', 0.005, 77.0, ensemble='nve')
    want = AR * AMU * (1000 * v) ** 2
    said, records = panels(program, top / 'nve')
    want = want.sum() / len(v) / (3 * (125 - 1) * KB)
    check(near(float(records['ECCE-MDSPEED'][0][2]), want, 1e-4), 'constant energy: the temperature is that of the speeds',
          (records['ECCE-MDSPEED'][0][2], want))
    argon(top / 'short', 1e-5)
    said = panels(program, top / 'short')[0]
    check('have moved only' in said and 'half the box' not in said, 'hardly moved, as in a solid: D is warned of, the box is not', said)
    argon(top / 'flight', 0, drift=0.2)
    said = panels(program, top / 'flight')[0]
    check('grows as t^2.0' in said, 'free flight: D is warned of', said)


def test_half_box(program, top):
    """#1485: a gas that crosses half the box between two frames."""
    if not program:
        return
    for name, interval, frames, images in (('close', 1.0, 600, False), ('far', 20.0, 120, False), ('images', 20.0, 120, True)):
        folder = top / ('neon-' + name)
        path = neon(folder, interval, frames, images)
        said, records = panels(program, folder)
        record = records['ECCE-MDMSD'][0]
        times, values = numbers(record[2]), numbers(record[3])
        true = msd(path, np.round(times / interval).astype(int))
        d = float(re.search(r'\((\S+) nm2/ps\)', said).group(1))
        if name == 'far':
            check(d < 0.7 * NE_D, 'neon, 20 ps: the folded path gives too small a D, %.3f for %.3f nm2/ps' % (d, NE_D))
            check('probably too small' in said and 'write frames more often, or use a larger box' in said,
                  'neon, 20 ps: D is warned of', said)
            check(len(record) == 5 and numbers(record[4])[0] > 0.1, 'neon, 20 ps: the panel is told', record[4:])
        else:
            check(near(values, true, 2e-3) and abs(d / NE_D - 1) < 0.15, 'neon, %s: D is right, %.3f for %.3f nm2/ps' % (name, d, NE_D), said)
            check('warning' not in said and len(record) == 4, 'neon, %s: nothing to warn of' % name, said)


def test_energy(program, top):
    """The averages of the table of a stored run."""
    folder = top / 'energy' / 'Outputs'
    folder.mkdir(parents=True)
    text = (HERE / 'ecce_results/water-npt/eccemd.mdout').read_text()
    (folder / 'eccemd.mdout').write_text(text)
    names, rows = None, []
    for w in (line.split() for line in text.splitlines()):
        if w[:2] == ['step', 'time']:
            names = w
        elif names and len(w) == len(names):
            rows.append([float(s) for s in w])
        elif rows:
            break
    table = dict(zip(names, np.array(rows).T))
    res = tool(program, folder.parent, 'energy', '--terms', 'Density,Temperature')
    got = {s['name']: s for s in res.get('summary') or []}
    check(got and near([got['Density']['average'], got['Density']['rmsd'], got['Temperature']['average']],
                       [1000 * table['density'].mean(), 1000 * table['density'].std(), table['temperature'].mean()], 1e-9),
          'constant pressure: density and temperature are averaged as numpy does', res)
    late = table['time'] >= 0.2
    res = tool(program, folder.parent, 'energy', '--terms', 'Density', '--begin', '0.2')
    check(0 < late.sum() < len(late) and near(res['summary'][0]['average'], 1000 * table['density'][late].mean(), 1e-9),
          'constant pressure: from a given time')
    # With a production start the curve keeps the whole run, the averages start there.
    stage = re.sub(r'^(\s*step\s+time)', r'averages from step 100, 0.200000 ps\n\1', text, count=1, flags=re.M)
    (folder / 'eccemd.mdout').write_text(stage)
    res = tool(program, folder.parent, 'energy', '--terms', 'Density')
    check(len(res['series'][0]['values']) == len(late) and res.get('begin') == 0.2 and res.get('averages_from') == 0.2
          and near(res['summary'][0]['average'], 1000 * table['density'][late].mean(), 1e-9),
          'production: whole curve, averages from its start', res)
    res = tool(program, folder.parent, 'energy', '--terms', 'Density', '--begin', '0')
    check(near(res['summary'][0]['average'], 1000 * table['density'].mean(), 1e-9) and 'begin' not in res,
          'production: the start time 0 averages the whole run')


def job(top, name, mda, source, status=0):
    """gensub's script with a stand-in for ecce-md that leaves a stored trajectory."""
    folder, user = top / name, top / name / 'user'
    (user / '.ECCE').mkdir(parents=True)
    (folder / 'eccemd.mdin').write_text((source / 'eccemd.mdin').read_text())
    fake = folder / 'fake.sh'
    fake.write_text('#!/bin/sh\ncp "%s" eccemd.gro\necho %s\nexit %d\n' % (
        source / 'eccemd.gro', 'failed' if status else 'ecce-md finished normally', status))
    fake.chmod(0o755)
    env = dict(os.environ, ECCE_HOME=str(REPO), HOME=str(user), ECCE_REALUSERHOME=str(user), ECCE_ECCEMD=str(fake),
               ECCE_MDANALYSIS=str(mda))
    said = ''
    for argv in ([sys.executable, str(REPO / 'scripts/gensub'), '-H', 'localhost', '-Q', 'Shell', '-c', 'ECCE-MD', '-r', str(folder),
                  '-i', 'eccemd.mdin', '-o', 'eccemd.mdout', '-f', 'submit__md', '-n', '1'], ['sh', 'submit__md']):
        said += subprocess.run(argv, cwd=str(folder), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               universal_newlines=True, timeout=120).stdout
    logs = said + ''.join(p.read_text(errors='replace') for p in folder.iterdir() if p.is_file() and p.name != 'submit__md'
                          and p.suffix != '.gro')
    state = re.search(r'Final exit status = (\S+)', logs)
    check(state and (state.group(1) == '0') == (status == 0), name + ': the job keeps the status of ecce-md', logs[-2000:])
    return folder, logs


def test_job(program, top):
    if os.name == 'nt':
        return
    source = top / 'jobsource'
    argon(source, 0.005, frames=20, n=20)
    folder, logs = job(top, 'job-without', top / 'absent', source)
    # An ECCE installed here is found on PATH; it cannot be hidden.
    said = 'MD analysis' if shutil.which('ecce-mdanalysis') else 'MD analysis skipped'
    check(said in logs and not (folder / 'ecce-parse-md.txt').exists(), 'job: a host without mdanalysis says so', logs[-1500:])
    # A stand-in that fails must not fail the job or leave half a file.
    bad = top / 'bad.sh'
    bad.write_text('#!/bin/sh\necho half > ecce-parse-md.txt\necho no luck\nexit 1\n')
    bad.chmod(0o755)
    folder, logs = job(top, 'job-bad', bad, source)
    check('MD analysis failed: no luck' in logs and not (folder / 'ecce-parse-md.txt').exists(), 'job: a failed analysis is only logged')
    folder, logs = job(top, 'job-stopped', bad, source, status=3)
    check('MD analysis' not in logs, 'job: a run that failed is not analysed there')
    if not program:
        return
    folder, logs = job(top, 'job', program, source)
    made = folder / 'ecce-parse-md.txt'
    if check(made.exists(), 'job: the analysis is made', logs[-1500:]):
        out = subprocess.run([sys.executable, str(PARSERS / 'gromacs.md')], input=made.read_text(), stdout=subprocess.PIPE,
                             universal_newlines=True).stdout
        check('key: MDSPEED' in out and 'key: MDMSD' in out, 'job: and becomes the two properties', out[:300])


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--program', type=Path)
    a = ap.parse_args()
    program = a.program.resolve() if a.program else None
    with tempfile.TemporaryDirectory() as t:
        for part in (test_argon, test_water, test_temperature_and_warnings, test_half_box, test_energy, test_job):
            part(program, Path(t))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
