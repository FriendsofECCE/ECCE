#!/usr/bin/env python3
"""ecce-gmxanalysis chains (#1208): radius of gyration and end-to-end distance of each
chain, for GROMACS, ECCE-MD and LAMMPS runs, by the one mdanalysis --chains.

    chains_test.py MDANALYSIS

Made here: three chains of six beads (heavier ends) and two single beads in a 2 nm box,
crossing its edges, as an ECCE-MD .gro and as a LAMMPS dump in Angstrom; every number is
computed again here from the unwrapped positions.  Stored: tests/martini/data/dppc-32.xtc
(32 DPPC), frame 0 computed here from its positions as mdanalysis --gro writes them.
No numpy, no gmx.
"""
import json
import math
import os
import random
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
failed = 0


def check(ok, what, detail=''):
    global failed
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else ': %s' % (detail,)))
    failed += not ok
    return ok


def ask(env, calc, *args):
    r = subprocess.run([sys.executable, str(REPO / 'scripts' / 'ecce_gmxanalysis.py'), str(calc), *args, '--json'],
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding='utf-8')
    return json.loads(r.stdout) if r.stdout.strip() else {'error': r.stderr}


def sizes(chains, masses):
    """[(Rg, Ree)] of chains of unwrapped positions."""
    out = []
    for xs, ms in zip(chains, masses):
        m = sum(ms)
        c = [sum(w * x[k] for w, x in zip(ms, xs)) / m for k in range(3)]
        rg2 = sum(w * sum((x[k] - c[k]) ** 2 for k in range(3)) for w, x in zip(ms, xs)) / m
        out.append((math.sqrt(rg2), math.dist(xs[0], xs[-1])))
    return out


def expected(frames, masses):
    per = [sizes(f, masses) for f in frames]
    flat = [s for p in per for s in p]
    n = len(flat)
    mean = [sum(s[k] for s in flat) / n for k in (0, 1)]
    sd = [math.sqrt(sum((s[k] - mean[k]) ** 2 for s in flat) / n) for k in (0, 1)]
    ratio = sum(s[1] ** 2 for s in flat) / sum(s[0] ** 2 for s in flat)
    curve = [[sum(s[k] for s in p) / len(p) for p in per] for k in (0, 1)]
    return curve, mean, sd, ratio


def summary(res):
    return {s['name']: s['value'] for s in res.get('summary', [])}


def compare(res, curve, mean, sd, ratio, unit, where, tol=1e-4):
    if not check('error' not in res and len(res.get('series', [])) == 2, where + ': Rg and end-to-end curves', res):
        return
    got = summary(res)
    rg, ree = (s['values'] for s in res['series'])
    print('     frame 0: Rg %.5f %s (by hand %.5f), end-to-end %.5f (by hand %.5f)'
          % (rg[0], unit, curve[0][0], ree[0], curve[1][0]))
    print('     mean Rg %.5f +- %.5f, mean end-to-end %.5f +- %.5f, <Ree2>/<Rg2> %.4f'
          % (got['mean Rg'], got['s.d. of Rg'], got['mean end-to-end distance'],
             got['s.d. of end-to-end distance'], got['<Ree²>/<Rg²>']))
    check(abs(rg[0] - curve[0][0]) < tol and abs(ree[0] - curve[1][0]) < tol, where + ': frame 0 as by hand')
    check(len(rg) == len(curve[0]) and max(abs(a - b) for a, b in zip(rg + ree, curve[0] + curve[1])) < tol,
          where + ': every frame as by hand')
    check(abs(got['mean Rg'] - mean[0]) < tol and abs(got['mean end-to-end distance'] - mean[1]) < tol,
          where + ': means as by hand', (got, mean))
    check(abs(got['s.d. of Rg'] - sd[0]) < tol and abs(got['s.d. of end-to-end distance'] - sd[1]) < tol,
          where + ': s.d. over chains and frames as by hand', (got, sd))
    check(abs(got['<Ree²>/<Rg²>'] - ratio) < 1e-3, where + ': <Ree2>/<Rg2>', (got, ratio))
    check(all(s['unit'] == unit for s in res['series']), where + ': in ' + unit, res['series'])


def made_chains():
    """Unwrapped positions (nm, multiples of 0.001) of 3 chains of 6 and 2 single beads, 5 frames."""
    rnd = random.Random(1208)
    start = [[(1.4 + 0.3 * i, 0.5, 1.0) for i in range(6)]]         # a rod across x = 2
    for y0 in (1.9, 0.05):
        x = [(0.4, y0, 1.95)]
        while len(x) < 6:
            d = [rnd.gauss(0, 1) for _ in range(3)]
            n = math.sqrt(sum(v * v for v in d))
            x.append(tuple(x[-1][k] + 0.3 * d[k] / n for k in range(3)))
        start.append(x)
    singles = [(1.0, 1.0, 0.2), (0.3, 1.5, 1.5)]
    frames = []
    for f in range(5):
        shift = 0.37 * f
        moved = [[tuple(round(p[k] + (shift if k == 0 else 0) + rnd.uniform(-0.05, 0.05), 3) for k in range(3))
                  for p in c] for c in start]
        frames.append((moved, singles))
    return frames


MASSES = [[2.0, 1.0, 1.0, 1.0, 1.0, 2.0]] * 3
BOX = 2.0


def eccemd_calc(folder, frames):
    out = folder / 'Outputs'
    out.mkdir(parents=True)
    (out / 'eccemd.mdin').write_text('# ecce-type E 2.0 C\n# ecce-type B 1.0 C\n# ecce-type W 1.0 O\n')
    text = []
    for k, (chains, singles) in enumerate(frames):
        lines = []
        for c, chain in enumerate(chains):
            for i, p in enumerate(chain):
                lines.append((c + 1, 'PE', 'E' if i in (0, 5) else 'B', p))
        for s, p in enumerate(singles):
            lines.append((4 + s, 'SOL', 'W', p))
        text.append('made t= %.1f\n%d\n' % (10.0 * k, len(lines)))
        text += ['%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n' % ((r, n, a, i + 1) + tuple(v % BOX for v in p))
                 for i, (r, n, a, p) in enumerate(lines)]
        text.append('%10.5f%10.5f%10.5f\n' % (BOX, BOX, BOX))
    (out / 'eccemd.gro').write_text(''.join(text))
    return folder


def lammps_calc(folder, frames):
    """real units: Angstrom, fs; 2 fs steps, a frame every 5000 steps (10 ps)."""
    out = folder / 'Outputs'
    out.mkdir(parents=True)
    atoms, n = [], 0
    chains, singles = frames[0]
    for c, chain in enumerate(chains):
        for i, p in enumerate(chain):
            n += 1
            atoms.append('%d %d %d 0 %.4f %.4f %.4f' % ((n, c + 1, 1 if i in (0, 5) else 2) + tuple(10 * v % 20 for v in p)))
    for s, p in enumerate(singles):
        n += 1
        atoms.append('%d %d 3 0 %.4f %.4f %.4f' % ((n, 4 + s) + tuple(10 * v for v in p)))
    lines = ['units real', 'atom_style full', 'read_data lammps.data', 'timestep 2',
             'dump trajectory all custom 5000 lammps.lammpstrj id element x y z', 'dump_modify trajectory sort id',
             'fix 1 all nve', 'run 20000', 'quit', '# ecce-data begin', 'LAMMPS data file', '', '%d atoms' % n, '',
             '0.0 20 xlo xhi', '0.0 20 ylo yhi', '0.0 20 zlo zhi', '', 'Masses', '',
             '1 2.0 # E', '2 1.0 # B', '3 1.0 # W', '', 'Atoms # full', ''] + atoms + ['', 'Bonds', '', '1 1 1 2', '# ecce-data end']
    (out / 'lammps.lmpin').write_text('\n'.join(lines) + '\n')
    text = []
    for k, (chains, singles) in enumerate(frames):
        pts = [(1 if i in (0, 5) else 2, p) for chain in chains for i, p in enumerate(chain)] + [(3, p) for p in singles]
        text.append('ITEM: TIMESTEP\n%d\nITEM: NUMBER OF ATOMS\n%d\nITEM: BOX BOUNDS pp pp pp\n0 20\n0 20\n0 20\n'
                    'ITEM: ATOMS id element x y z\n' % (5000 * k, len(pts)))
        text += ['%d %s %.4f %.4f %.4f\n' % ((i + 1, 'O' if t == 3 else 'C') + tuple(10 * v % 20 for v in p))
                 for i, (t, p) in enumerate(pts)]
    (out / 'lammps.lammpstrj').write_text(''.join(text))
    return folder


def dppc(env, program, tmp):
    """The stored Martini run; masses as in Martini 3 (S beads 54, others 72)."""
    top = []
    for line in (REPO / 'tests' / 'martini' / 'data' / 'dppc-32.top').read_text().splitlines():
        w = line.split(';')[0].split()
        if len(w) in (6, 7) and w[0].isdigit():
            line = ' '.join(w[:6] + [w[6] if len(w) > 6 else '0', '54.0' if w[1].startswith('S') else '72.0'])
        top.append(line)
    calc = tmp / 'dppc'
    (calc / 'Outputs').mkdir(parents=True)
    (calc / 'Outputs' / 'ecce_pp.top').write_text('\n'.join(top) + '\n')
    xtc = REPO / 'tests' / 'martini' / 'data' / 'dppc-32.xtc'
    (calc / 'Outputs' / 'traj.xtc').write_bytes(xtc.read_bytes())
    res = ask(env, calc, 'chains', '--group', 'molecule:DPPC', '--gmx', str(tmp / 'none'))
    got = summary(res)
    check(got.get('chains') == 32 and len(res.get('x', {}).get('values', [])) == 11, 'dppc: 32 chains, 11 frames', res)
    # Frame 0 by hand: the positions as mdanalysis --gro writes them (3 decimals, as in the .xtc).
    beads = ['NC3', 'PO4', 'GL1', 'GL2', 'C1A', 'C2A', 'C3A', 'C4A', 'C1B', 'C2B', 'C3B', 'C4B']
    names = ['%d DPPC %s' % (m + 1, b) for m in range(32) for b in beads] + ['%d W W' % (33 + w) for w in range(480)]
    (tmp / 'names.txt').write_text('\n'.join(names) + '\n')
    r = subprocess.run([program, '--gro', str(tmp / 'names.txt'), '--traj', str(xtc), '0:%s' % (tmp / 'f0.gro')],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding='utf-8')
    if not check(r.returncode == 0, 'dppc: frame 0 written', r.stdout):
        return
    rows = (tmp / 'f0.gro').read_text().splitlines()
    box = [float(v) for v in rows[-1].split()[:3]]
    pos = [tuple(float(l[20 + 8 * k:28 + 8 * k]) for k in range(3)) for l in rows[2:2 + 32 * 12]]
    chains = []
    for m in range(32):
        x = [pos[12 * m]]
        for p in pos[12 * m + 1:12 * m + 12]:         # each bead the image nearest the one before
            x.append(tuple(p[k] - box[k] * round((p[k] - x[-1][k]) / box[k]) for k in range(3)))
        chains.append(x)
    ms = [[54.0 if t in ('GL1', 'GL2', 'C1A', 'C1B') else 72.0 for t in beads]] * 32     # SN4a and SC1
    one = sizes(chains, ms)
    rg = sum(s[0] for s in one) / 32
    ree = sum(s[1] for s in one) / 32
    if check('error' not in res, 'dppc: analysed', res):
        print('     frame 0: Rg %.4f nm (by hand %.4f), end-to-end %.4f nm (by hand %.4f); mean Rg %.4f +- %.4f, '
              'end-to-end %.4f +- %.4f' % (res['series'][0]['values'][0], rg, res['series'][1]['values'][0], ree,
                                           got['mean Rg'], got['s.d. of Rg'], got['mean end-to-end distance'],
                                           got['s.d. of end-to-end distance']))
        check(abs(res['series'][0]['values'][0] - rg) < 1e-3 and abs(res['series'][1]['values'][0] - ree) < 1e-3,
              'dppc: frame 0 as by hand')
        check(0.4 < got['mean Rg'] < 1.0 and 1.0 < got['mean end-to-end distance'] < 3.0, 'dppc: sizes of a lipid', got)


def main():
    program = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory(prefix='chains-') as tmp:
        tmp = Path(tmp)
        env = dict(os.environ, ECCE_MDANALYSIS=program, ECCE_HOME=str(REPO))
        env.pop('ECCE_GROMACS', None)
        frames = made_chains()
        unwrapped = [f[0] for f in frames]
        check(any(int(p[k] // BOX) != int(c[0][k] // BOX) for f in unwrapped for c in f for p in c for k in range(3)),
              'the made chains cross the edge of the box')
        curve, mean, sd, ratio = expected(unwrapped, MASSES)

        for code in ('eccemd', 'lammps'):
            offer = (REPO / 'scripts' / 'parsers' / (code + '.mdsystem')).read_text()
            check('chains' in next(l for l in offer.splitlines() if l.startswith('analyses ')).split(),
                  code + ': offered by its .mdsystem')

        print('== ECCE-MD')
        calc = eccemd_calc(tmp / 'eccemd', frames)
        res = ask(env, calc, 'chains', '--group', 'residue:PE')
        compare(res, curve, mean, sd, ratio, 'nm', 'ECCE-MD')
        check(res.get('x', {}).get('values') == [0, 10, 20, 30, 40], 'ECCE-MD: times', res.get('x'))
        late = ask(env, calc, 'chains', '--group', 'residue:PE', '--begin', '25')
        check(summary(late).get('chains') == 3 and len(late.get('x', {}).get('values', [])) == 2,
              'ECCE-MD: --begin 25 takes the last two frames', late)
        res = ask(env, calc, 'chains', '--group', 'all')
        check(any('2 molecules with a single atom' in n for n in res.get('notes', [])),
              'ECCE-MD: single beads left out, and said', res.get('notes'))
        check('error' in ask(env, calc, 'chains', '--group', 'residue:SOL'), 'ECCE-MD: no chain is an error')

        print('== LAMMPS')
        calc = lammps_calc(tmp / 'lammps', frames)
        res = ask(env, calc, 'chains', '--group', 'all')
        compare(res, curve, mean, sd, ratio, 'nm', 'LAMMPS')

        print('== GROMACS, stored')
        dppc(env, program, tmp)
    print('%d failed' % failed)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
