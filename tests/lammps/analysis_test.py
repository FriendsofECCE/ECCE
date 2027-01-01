#!/usr/bin/env python3
"""MD Analysis of LAMMPS runs (#1484): dumps made here, with the box tilted and
moving, the atoms unsorted and the molecules in pieces, through ecce-gmxanalysis
and mdanalysis; every number against numpy.

  analysis_test.py --program mdanalysis
"""
import argparse
import itertools
import math
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'md'))
from ecce_analysis_test import KB, AMU, maxwell, mean_speed, msd, near, np, numbers, tool    # noqa: E402
from ecce_input_test import PARSERS, Checker    # noqa: E402

check = Checker()
IMAGES = np.array(list(itertools.product((-1, 0, 1), repeat=3)))
OW, HW = 15.9994, 1.00794
FORMS = ('xs ys zs', 'x y z', 'xu yu zu', 'xsu ysu zsu', 'x y z ix iy iz')


def write_dump(path, rng, ids, words, x, v, cells, origins, steps, form, cut=False):
    """x (unwrapped) and v in the units of the run; cells: rows a, b, c."""
    names = form.split()
    with open(str(path), 'w') as h:
        for xx, vv, cell, lo, step in zip(x, v, cells, origins, steps):
            xy, xz, yz = cell[1, 0], cell[2, 0], cell[2, 1]
            tilted = bool(xy or xz or yz)
            low = [lo[0] + min(0, xy, xz, xy + xz), lo[1] + min(0, yz), lo[2]]
            high = [lo[0] + cell[0, 0] + max(0, xy, xz, xy + xz), lo[1] + cell[1, 1] + max(0, yz), lo[2] + cell[2, 2]]
            h.write('ITEM: TIMESTEP\n%d\nITEM: NUMBER OF ATOMS\n%d\nITEM: BOX BOUNDS %spp pp pp\n' % (step, len(ids), 'xy xz yz ' if tilted else ''))
            for k, t in enumerate((xy, xz, yz)):
                h.write('%.10g %.10g' % (low[k], high[k]) + (' %.10g\n' % t if tilted else '\n'))
            s = (xx - lo) @ np.linalg.inv(cell)
            turn = np.floor(s)
            columns = dict(zip(('xu', 'yu', 'zu'), xx.T))
            columns.update(zip(('xsu', 'ysu', 'zsu'), s.T))
            columns.update(zip(('xs', 'ys', 'zs'), (s - turn).T))
            columns.update(zip(('x', 'y', 'z'), (xx - turn @ cell).T))
            columns.update(zip(('ix', 'iy', 'iz'), turn.T))
            columns.update(zip(('vx', 'vy', 'vz'), vv.T))
            h.write('ITEM: ATOMS vz ' + ' '.join(names) + ' element id vy vx\n')
            for i in rng.permutation(len(ids)):
                h.write('%.9f ' % columns['vz'][i] + ' '.join('%d' % columns[n][i] if n[0] == 'i' else '%.9f' % columns[n][i] for n in names) +
                        ' %s %d %.9f %.9f\n' % (words[i], ids[i], columns['vy'][i], columns['vx'][i]))
        if cut:     # a run stopped while it wrote
            h.write('ITEM: TIMESTEP\n99\nITEM: NUMBER OF ATOMS\n%d\nITEM: BOX BOUNDS pp pp pp\n0 9\n0 9\n0 9\nITEM: ATOMS id x y z\n1 0.1 0.' % len(ids))


def deck(folder, units, step, thermostat, style, masses, atoms, box, elements=''):
    lines = ['units ' + units, 'atom_style ' + style, 'read_data lammps.data', 'timestep %g' % step,
             'dump trajectory all custom 10 lammps.lammpstrj id element xu yu zu', 'dump_modify trajectory sort id' + elements,
             thermostat, 'run 1000', 'quit', '# ecce-data begin', 'LAMMPS data file', '', '%d atoms' % len(atoms), '',
             '0.0 %g xlo xhi' % box, '', 'Masses', ''] + masses + ['', 'Atoms # ' + style, ''] + atoms + ['', 'Bonds', '', '1 1 1 2', '# ecce-data end']
    (folder / 'lammps.lmpin').write_text('\n'.join(lines) + '\n')


def mdanalysis(program, folder):
    done = subprocess.run([sys.executable, str(PARSERS / 'lammps_mdsystem.py'), str(folder / 'lammps.lmpin')],
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    check(done.returncode == 0, folder.name + ': the run is described', done.stderr)
    (folder / 'ecce.mdsystem').write_text(done.stdout)
    out = folder / 'ecce-parse-md.txt'
    done = subprocess.run([str(program), '--system', str(folder / 'ecce.mdsystem'), '--traj', str(folder / 'lammps.lammpstrj'),
                           '--out', str(out)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    check(done.returncode == 0, folder.name + ': mdanalysis ran', done.stdout)
    records = {}
    for line in out.read_text().splitlines() if out.exists() else []:
        kind, record = line.split()
        records.setdefault(kind, []).append(record.split(';'))
    return done.stdout, records


def pairs(x, cells, ref, sel, bin, nr):
    """Counts per bin over all images near enough, the sheared ones included."""
    edges = np.concatenate([[0], (np.arange(nr + 1) + 0.5) * bin])
    total = np.zeros(nr + 1)
    for xx, cell in zip(x, cells):
        d = (xx[sel][None] - xx[ref][:, None]) @ np.linalg.inv(cell)
        d = (d - np.round(d)) @ cell
        r = np.sqrt(((d[..., None, :] + IMAGES @ cell) ** 2).sum(-1)).min(-1)
        total += np.histogram(r[np.asarray(ref)[:, None] != np.asarray(sel)[None]], edges)[0]
    return total, 4 / 3 * math.pi * (edges[1:] ** 3 - edges[:-1] ** 3)


def compare_rdf(program, folder, one, two, ref, sel, x, cells, unit, bin=0.0203):
    res = tool(program, folder, 'rdf', '--ref', one, '--sel', two, '--bin', str(bin))
    if not check(not res.get('error'), folder.name + ': g(r) computed', res.get('error')):
        return
    g, cn = (np.array(s['values']) for s in res['series'])
    counts, shells = pairs(x, cells, ref, sel, bin, len(g) - 1)
    half = min(np.diagonal(c).min() for c in cells) / 2
    check(len(g) == int(half / bin) + 1 and res['x']['unit'] == unit, folder.name + ': g(r) goes to half the box, in ' + unit)
    density = len(sel) * np.mean([1 / np.linalg.det(c) for c in cells])
    got = g * density * shells * len(ref) * len(x)
    check(counts.sum() > 1000 and np.all(np.abs(got - counts) < 2.01 + 1e-6 * counts),
          folder.name + ": g(r): the pairs in every bin are numpy's", (got[:9], counts[:9]))
    check(abs(cn[-1] * len(ref) * len(x) - counts[:-1].sum() - counts[-1] / 2) <= counts[-1] / 2 + 2, folder.name + ': so is the coordination number')


def compare_profile(program, folder, group, idx, axis, x, cells, origins, weight, unit, slices=12):
    res = tool(program, folder, 'density', '--group', group, '--axis', 'xyz'[axis], '--slices', str(slices),
               '--dens', 'mass' if weight else 'number')
    if not check(not res.get('error'), folder.name + ': profile computed', res.get('error')):
        return
    want = np.zeros(slices)
    for xx, cell, lo in zip(x, cells, origins):
        s = ((xx[idx] - lo) @ np.linalg.inv(cell))[:, axis] % 1
        want += np.histogram(s, slices, (0, 1))[0] * (weight or 1) * slices / np.linalg.det(cell) / len(x)
    #  An atom on the edge of a slice may round either way.
    one = (weight or 1) * slices / np.linalg.det(cells[0]) / len(x)
    check(np.all(np.abs(np.array(res['series'][0]['values']) - want) < 1.01 * one + 1e-6 * want) and res['series'][0]['unit'] == unit,
          folder.name + ': density along ' + 'xyz'[axis] + " is numpy's", (res['series'][0], want))
    if axis == 2:
        check(near(res['x']['values'][0] * 2 * slices, np.mean([c[2, 2] for c in cells]), 1e-5), folder.name + ': along the height of the cell')


def test_water(program, top):
    """real units (fs, Angstrom), 40 flexible waters: all O before all H."""
    rng, n, frames, dt = np.random.default_rng(1484), 40, 60, 100
    mass = np.array([OW] * n + [HW] * 2 * n)
    mol = np.concatenate([np.arange(n), np.repeat(np.arange(n), 2)])
    start = rng.uniform(0, 14, (n, 3))
    walk = np.cumsum(rng.normal(0, 0.35, (frames, n, 3)), 0) + start
    x = walk[:, mol] + rng.normal(0, 0.4, (frames, 3 * n, 3))
    v = np.stack([maxwell(rng, (frames, 3), m, 300) / 100 for m in mass], 1)
    scale = 1 + 0.01 * np.sin(np.arange(frames))
    cells = [np.array([[14, 0, 0], [-4.5, 13, 0], [3, -5, 15.]]) * s for s in scale]
    origins = [np.array([-3, 2, 5.]) - 7 * (s - 1) for s in scale]
    ids = np.arange(3 * n) * 2 + 5                      # gaps, as after a deletion
    atoms = ['%d %d %d 0 %.3f %.3f %.3f' % ((ids[i], mol[i] + 1, 2 if i < n else 1) + tuple(x[0, i])) for i in rng.permutation(3 * n)]
    com = np.stack([(x * mass[None, :, None])[:, mol == m].sum(1) / (OW + 2 * HW) for m in range(n)], 1)
    for form in FORMS:
        folder = top / ('water ' + form.split()[0] + (' images' if 'ix' in form else ''))
        folder.mkdir()
        deck(folder, 'real', 2.0, 'fix 1 all nvt temp 300 300 100', 'full', ['1 1.00794 # Hw', '2 15.9994 # Ow'], atoms, 14)
        #  Wrapped coordinates in a changing box do not tell the path exactly.
        fixed = form in FORMS[:2]
        write_dump(folder / 'lammps.lammpstrj', rng, ids, ['O'] * n + ['H'] * 2 * n, x, v, cells[:1] * frames if fixed else cells,
                   origins[:1] * frames if fixed else origins, np.arange(frames) * dt, form, cut=form == FORMS[-1])
        said, records = mdanalysis(program, folder)
        curves = {r[0]: r for r in records.get('ECCE-MDMSD', [])}
        check(list(curves) == ['H2O'], folder.name + ': one kind of molecule', list(curves))
        lag, d2 = (numbers(f) for f in curves['H2O'][-2:])
        steps = np.round(lag / 0.2).astype(int)
        check(near(lag, steps * 0.2, 1e-5) and near(d2, msd(com / 10, steps), 2e-4), folder.name + ": the displacement is numpy's",
              (d2[:4], msd(com / 10, steps)[:4]))
    names = tool(program, folder, 'groups')['groups']
    check([g['name'] for g in names['atomnames']] == ['Ow', 'Hw'] and [g['name'] for g in names['elements']] == ['O', 'H'],
          'water: groups by element and atom type', names)
    speeds = {r[0]: r for r in records['ECCE-MDSPEED']}
    size = np.linalg.norm(v, axis=2) * 1e5              # Angstrom/fs to m/s
    for kind, idx, m in (('O', slice(0, n), OW), ('H', slice(n, None), HW)):
        line = next(l for l in said.splitlines() if l.startswith('speeds ' + kind))
        mean, mb = float(line.split('mean ')[1].split()[0]), float(line.split('(MB ')[1].split(')')[0])
        check(kind in speeds and abs(mean - size[:, idx].mean()) < 0.06 and abs(mb - mean_speed(m, 300)) < 0.06, 'water: speeds of ' + kind, line)
    o, h = list(range(n)), list(range(n, 3 * n))
    nm = [c / 10 for c in cells]
    compare_rdf(program, folder, 'element:O', 'atom:Hw', o, h, x / 10, nm, 'nm')
    for axis in range(3):
        compare_profile(program, folder, 'element:H', h, axis, x / 10, nm, [a / 10 for a in origins], None, 'nm⁻³')
    compare_profile(program, folder, 'molecule:H2O & element:O', o, 2, x / 10, nm, [a / 10 for a in origins], OW * 1.66053906660, 'kg m⁻³')


def test_far(program, top):
    """metal units, a gas: unwrapped steps of more than half a box are kept."""
    rng, n, frames = np.random.default_rng(7), 80, 30
    folder = top / 'gas'
    folder.mkdir()
    v0 = maxwell(rng, (n, 3), 39.948, 300) * 10
    v0 -= v0.mean(0)                                    # as ECCE's runs start
    x = rng.uniform(0, 12, (n, 3)) + v0 * (np.arange(frames) * 5.0)[:, None, None]
    cells = [np.diag([12, 13, 14.])] * frames
    deck(folder, 'metal', 0.005, 'fix 1 all nve', 'charge', ['1 39.948 # Ar'], ['%d 1 0 %g %g %g' % ((i + 1,) + tuple(x[0, i])) for i in range(n)], 12)
    write_dump(folder / 'lammps.lammpstrj', rng, np.arange(n) + 1, ['Ar'] * n, x, np.array([v0] * frames), cells, [np.zeros(3)] * frames,
               np.arange(frames) * 1000, 'xu yu zu')
    said, records = mdanalysis(program, folder)
    lag, d2 = (numbers(f) for f in records['ECCE-MDMSD'][0][-2:])
    check(near(d2, (v0 ** 2).sum(1).mean() / 100 * lag ** 2, 1e-3), 'gas: free flight over many boxes', (lag[:3], d2[:3]))
    t = ((v0 / 10) ** 2).sum() * 39.948 * AMU * 1e6 / KB / (3 * (n - 1))
    check('%.1f K' % t in said, 'gas: at constant energy the temperature of the atoms', (said, t))


def test_reduced(program, top):
    """lj units: chains, numbers and names stay reduced and no panel file is made."""
    rng, n, length, frames = np.random.default_rng(3), 20, 5, 40
    folder = top / 'melt'
    folder.mkdir()
    N = n * length
    x = rng.uniform(0, 6, (N, 3)) + np.cumsum(rng.normal(0, 0.5, (frames, n, 3)), 0)[:, np.repeat(np.arange(n), length)]
    v = rng.normal(0, 1, (frames, N, 3))
    cells = [np.diag([6, 6, 6.])] * frames
    deck(folder, 'lj', 0.01, 'fix bath all langevin 1 1 2 77', 'bond', ['1 1.0 # bead'],
         ['%d %d 1 %g %g %g' % ((i + 1, i // length + 1) + tuple(x[0, i])) for i in range(N)], 6)
    write_dump(folder / 'lammps.lammpstrj', rng, np.arange(N) + 1, ['X'] * N, x, v, cells, [np.zeros(3)] * frames, np.arange(frames) * 100, 'xu yu zu')
    said, records = mdanalysis(program, folder)
    check(not records and 'not written: the run is in reduced units' in said, 'melt: no file for the panels', said)
    #  Without the folder: its random name may hold "nm".
    text = said.replace(str(folder), '')
    check(not any(u in text for u in ('m/s', 'nm', ' ps', ' K')) and 'sigma2/tau (reduced)' in said, 'melt: no physical unit', said)
    line = next(l for l in said.splitlines() if l.startswith('speeds'))
    check('T_ref 1:' in line and abs(float(line.split('mean ')[1].split()[0]) - np.linalg.norm(v, axis=2).mean()) < 1e-4 and
          '(MB %.4f)' % math.sqrt(8 / math.pi) in line, 'melt: reduced speeds', line)
    com = x.reshape(frames, n, length, 3).mean(2)
    line = next(l for l in said.splitlines() if l.startswith('msd'))
    lo, hi = (float(q) for q in line.split('fit ')[1].split()[0].split('-'))
    lags = np.unique(np.clip(np.floor(20 ** (np.arange(120) / 119) + 0.5), 1, 20)).astype(int)
    lags = lags[(lags >= lo - 1e-6) & (lags <= hi + 1e-6)]
    D = np.polyfit(lags, msd(com, lags), 1)[0] / 6
    check(abs(float(line.split('D = ')[1].split()[0]) / D - 1) < 2e-3, 'melt: D of the chains', (line, D))
    everyone = list(range(N))
    compare_rdf(program, folder, 'atom:bead', 'all', everyone, everyone, x, cells, 'σ', 0.03)
    compare_profile(program, folder, 'all', everyone, 0, x, cells, [np.zeros(3)] * frames, 1, 'm σ⁻³')
    # With an equilibration of 20 frames, the average is that of the other 20.
    text = (folder / 'lammps.lmpin').read_text()
    (folder / 'lammps.lmpin').write_text(text.replace('run 1000', '# ecce-stage production from step 2000, 500 steps\nrun 1000'))
    compare_rdf(program, folder, 'atom:bead', 'all', everyone, everyone, x[20:], cells[20:], 'σ', 0.03)


def test_refusals(program, top):
    folder = top / 'gas'
    # Every analysis is offered now; comparing with another calculation is for GROMACS runs.
    check('GROMACS' in tool(program, folder, 'rms', '--group', 'all', '--against', 'calc', '--refcalc', str(folder)).get('error', ''),
          'rms against another calculation is refused')
    text = (folder / 'lammps.lmpin').read_text()
    for change, why in ((('run 1000', 'minimize 0 0 9 9'), 'minimisation'), (('units metal', 'units si'), 'unit style')):
        (folder / 'lammps.lmpin').write_text(text.replace(*change))
        check(why in tool(program, folder, 'groups').get('error', ''), 'refused with a reason: ' + why)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--program', type=Path, required=True)
    program = ap.parse_args().program.resolve()
    with tempfile.TemporaryDirectory() as t:
        for part in (test_water, test_far, test_reduced, test_refusals):
            part(program, Path(t))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
