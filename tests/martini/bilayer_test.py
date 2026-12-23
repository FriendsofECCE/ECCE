#!/usr/bin/env python3
"""The Martini 3 bilayer builder (#1201), without ECCE and without GROMACS: counts,
no two beads in one place, charge, box, topology against coordinates, the
recommended settings, and what is refused."""
import json
import math
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

PACK = Path(__file__).resolve().parents[2] / 'packs' / 'MARTINI'
sys.path.insert(0, str(PACK / 'parsers'))
import martini_bilayer as mb          # noqa: E402
import martini_membrane as mm         # noqa: E402

failed = 0


def check(ok, what, seen=''):
    global failed
    failed += not ok
    print('%s %s%s' % ('ok  ' if ok else 'FAIL', what, '' if ok else ': %s' % (seen,)))


def closest(system):
    """The shortest distance between beads of different molecules, periodic."""
    box, size = system['box'], 1.0
    n = [int(b / size) for b in box]
    points = [(m, [x % b for x, b in zip(p, box)]) for m, one in enumerate(o for _, copies in system['molecules'] for o in copies) for p in one]
    cells = {}
    for m, p in points:
        cells.setdefault(tuple(int(x / b * k) % k for x, b, k in zip(p, box, n)), []).append((m, p))
    best = 9.0
    for (i, j, k), here in cells.items():
        near = {((i + a) % n[0], (j + b) % n[1], (k + c) % n[2]) for a in (-1, 0, 1) for b in (-1, 0, 1) for c in (-1, 0, 1)}
        for other in near:
            for m, p in here:
                for q, r in cells.get(other, ()):
                    if q > m:
                        best = min(best, math.dist((0, 0, 0), [d - b * round(d / b) for d, b in
                                                               zip((x - y for x, y in zip(p, r)), box)]))
    return best


def look(name, lipids, water, salt, want, seed=1, lower=None):
    system = mb.build(mb.FORCEFIELD, lipids, water, salt, seed, lower)
    check(dict(system['counts']) == want, name + ': counts', system['counts'])
    check(system['charge'] == 0, name + ': no net charge', system['charge'])
    near = closest(system)
    check(near > 0.30, name + ': no two molecules closer than 0.30 nm', near)
    check(all(0 <= x < b for _, copies in system['molecules'] for one in copies for p in one
              for x, b in zip(p[2:], system['box'][2:])), name + ': all inside the height of the box')
    check(min(system['box']) > 2 * 1.35, name + ': the box is wider than two neighbour lists', system['box'])
    return system


def main():
    popc = look('POPC', [('POPC', 64)], 15, 0.0, {'POPC': 128, 'W': 1920})
    # 1920 beads are 7680 waters: 0.15 mol/l is 20.8 pairs.
    look('POPC with salt', [('POPC', 64)], 15, 0.15, {'POPC': 128, 'W': 1920, 'NA': 21, 'CL': 21})
    mixed = look('POPC and POPG', [('POPC', 48), ('POPG', 16)], 15, 0.15,
                 {'POPC': 96, 'POPG': 32, 'W': 1920, 'NA': 53, 'CL': 21})
    for n in (16, 17, 31, 50):
        look('%d per leaflet' % n, [('DOPC', n)], 20, 0.0, {'DOPC': 2 * n, 'W': 40 * n}, n)
    look('long and short tails', [('DLPC', 20), ('DNPC', 20)], 15, 0.0, {'DLPC': 40, 'DNPC': 40, 'W': 1200})
    for name in ('DPPC', 'DOPC', 'POPE', 'POPG'):
        ions = {'NA': 128} if name == 'POPG' else {}
        look(name, [(name, 64)], 15, 0.0, {name: 128, 'W': 1920, **ions})
    uneven = look('POPC and cholesterol over POPE and POPG', [('POPC', 45), ('CHOL', 19)], 15, 0.0,
                  {'POPC': 45, 'CHOL': 19, 'POPE': 48, 'POPG': 10, 'W': 1830, 'NA': 10}, lower=[('POPE', 48), ('POPG', 10)])
    sides = mm.measure(uneven['box'], [(mol.name, b[1], p[2]) for mol, copies in uneven['molecules'] for one in copies
                                       for b, p in zip(mol.beads, one)])
    check((sides['upper'], sides['lower'], sides['core water']) == (64, 58, 0), 'each leaflet has its own lipids', sides)
    chol = mb.molecules(mb.FORCEFIELD)['CHOL']
    where = [one for mol, copies in uneven['molecules'] if mol.name == 'CHOL' for one in copies]
    check(all(abs(math.dist(one[i], one[j]) - want) < 1e-5 for one in where for (i, j), want in
              ((tuple(pair), d) for pair, d in chol.rigid.items())), 'cholesterol has the lengths of its constraints')
    check(len(chol.rigid) == 3 and len(chol.bonds) == 9 and {b for pair in chol.bonds for b in pair} == set(range(9)),
          'and every bead of it is drawn joined', chol.bonds)

    start = mb.build_random(mb.FORCEFIELD, [('POPC', 48), ('POPG', 16)], 8, 0.0, 3)
    check(dict(start['counts']) == {'POPC': 96, 'POPG': 32, 'W': 1024, 'NA': 32}, 'at random: counts', start['counts'])
    check(closest(start) > 0.37 and len(set(start['box'])) == 1, 'at random: a cube, no two molecules in one place',
          (closest(start), start['box']))
    ends = [math.dist(one[1], one[7]) and (one[1][2] - one[7][2]) / math.dist(one[1], one[7])
            for mol, copies in start['molecules'] if mol.name[:2] == 'PO' for one in copies]
    check(abs(sum(ends) / len(ends)) < 0.2 and abs(sum(z * z for z in ends) / len(ends) - 1 / 3) < 0.12,
          'at random: the lipids point everywhere')
    made = mm.measure(popc['box'], [(mol.name, b[1], p[2]) for mol, copies in popc['molecules'] for one in copies
                                    for b, p in zip(mol.beads, one)])
    check((made['upper'], made['lower'], made['core water']) == (64, 64, 0), 'two leaflets of 64, dry inside', made)
    check(abs(made['area'] - mb.START_AREA) < 1e-6, 'its area per lipid is measured as built', made['area'])
    check(4.0 < made['phosphate'] < 4.8, 'PO4 to PO4 near that of a bilayer', made['phosphate'])
    # A bilayer across the edge of the box measures the same.
    shifted = mm.measure(popc['box'], [(mol.name, b[1], (p[2] + popc['box'][2] / 2) % popc['box'][2])
                                       for mol, copies in popc['molecules'] for one in copies for b, p in zip(mol.beads, one)])
    check(abs(shifted['phosphate'] - made['phosphate']) < 1e-6, 'and across the edge of the box', shifted)

    for lipids, water, word in (([('XXXX', 64)], 15, 'no parameters'), ([('POPC', 4)], 15, 'at least 16'),
                                ([('POPC', 64)], 1, 'do not cover'), ([('W', 64)], 15, 'not a phospholipid'),
                                ([('CHOL', 64)], 15, 'alone makes no')):
        try:
            mb.build(mb.FORCEFIELD, lipids, water)
            text = 'built'
        except mb.BuildError as exc:
            text = str(exc)
        check(word in text, 'refused: %s' % word, text)

    with tempfile.TemporaryDirectory() as tmp:
        run = [sys.executable, str(PACK / 'parsers/martini_bilayer.py'), '--lipids', 'POPC:48,POPG:16', '--salt', '0.15', '--out']
        for folder in ('a', 'b'):
            subprocess.run(run + [str(Path(tmp) / folder)], check=True, stdout=subprocess.DEVNULL)
        out = Path(tmp) / 'a'
        files = {p.name: p.read_text() for p in out.iterdir()}
        check(files == {p.name: p.read_text() for p in (Path(tmp) / 'b').iterdir()}, 'one seed, one system')
        atoms = sum(len(m.beads) * len(c) for m, c in mixed['molecules'])
        lines = files['conf.gro'].splitlines()
        check(int(lines[1]) == atoms == len(lines) - 3, 'conf.gro holds every bead', lines[1])
        listed = [tuple(x.split()) for x in files['topol.top'].split('[ molecules ]')[1].splitlines() if x.strip()]
        rows = iter(lines[2:-1])
        order = [next(rows)[5:15].split() == [n, b[1]] for n, count in listed for _ in range(int(count))
                 for b in dict((m.name, m) for m, _ in mixed['molecules'])[n].beads]
        check(all(order), 'topol.top names the molecules in the order of conf.gro')
        beads = json.loads(files['beads.json'])
        radius = {t['name']: t['radius'] for t in beads['types']}
        check((radius['W'], radius['SN4a'], radius['TQ5']) == (2.35, 2.05, 1.77), 'radii from the force field', radius)
        kinds = len(radius)
        pairs = files['martini_beads.itp'].split('[ nonbond_params ]')[1].split('\n')
        check(len([x for x in pairs if x.strip()]) == kinds * (kinds + 1) // 2, 'every pair of the types, once')
        groups = Counter()
        for line in files['index.ndx'].splitlines():
            if line.startswith('['):
                group = line.strip('[] ')
            else:
                groups[group] += len(line.split())
        check(groups['Membrane'] + groups['Solvent'] == groups['System'] == atoms, 'index groups', groups)
        for name in ('settle', 'equilibrate', 'production'):
            mdp = dict([w.strip() for w in x.split('=')] for x in files[name + '.mdp'].splitlines() if '=' in x)
            check([mdp[k] for k in ('coulombtype', 'rcoulomb', 'rvdw', 'epsilon_r', 'rlist', 'verlet-buffer-tolerance',
                                    'pcoupltype')] == ['reaction-field', '1.1', '1.1', '15', '1.35', '-1', 'semiisotropic'],
                  name + ': the recommended settings', mdp)
        check(mdp['dt'] == '0.02', 'production with 20 fs', mdp['dt'])
    print('%d failed' % failed)
    return failed > 0


if __name__ == '__main__':
    sys.exit(main())
