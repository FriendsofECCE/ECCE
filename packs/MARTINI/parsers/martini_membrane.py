#!/usr/bin/env python3
"""Area per lipid and thickness of a Martini bilayer from a GROMACS run.

    martini_membrane.py --dir RUN [--run production] [--begin PS]

The Luzzati thickness is the height of the box less the height the water would
fill at its density far from the bilayer; it is what the Martini 3 lipid
benchmark calls D_B.  Errors are from five blocks of the run.
"""
import argparse
import math
import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

BLOCKS = 5
FAR = 0.8       # nm at each end of the box, seen from the bilayer, taken as bulk water


def frames(stream):
    """(time or None, box, [(residue, bead, z)]) of each frame of a .gro stream."""
    while True:
        title = stream.readline()
        if not title.strip():
            return
        time = re.search(r't=\s*([-\d.]+)', title)
        rows = [stream.readline() for _ in range(int(stream.readline()))]
        # Three equal columns after the 20 of the names; velocities follow.
        beads = [(r[5:10].strip(), r[10:15].strip(), float(r[36:44])) for r in rows]
        yield float(time.group(1)) if time else None, [float(x) for x in stream.readline().split()[:3]], beads


def measure(box, beads):
    """area per lipid, water density profile sums and PO4 heights of one frame."""
    lx, ly, lz = box
    tails = [z for _, name, z in beads if re.fullmatch(r'[CDT]\d[AB]', name)]
    # The mean on a circle: the bilayer may lie across the edge of the box.
    turn = 2 * math.pi / lz
    middle = math.atan2(sum(math.sin(z * turn) for z in tails), sum(math.cos(z * turn) for z in tails)) / turn

    def seen(z):
        z -= middle
        return z - lz * round(z / lz)
    heads = [seen(z) for _, name, z in beads if name == 'PO4']
    sterols = [seen(z) for _, name, z in beads if name == 'ROH']
    water = [abs(seen(z)) for res, _, z in beads if res == 'W']
    upper, lower = [z for z in heads if z > 0], [z for z in heads if z <= 0]
    if not upper or not lower:
        raise ValueError('the lipids form no two leaflets')
    bulk = sum(1 for z in water if z > lz / 2 - FAR) / (2 * FAR)
    # A sterol counts as a lipid of the leaflet its OH group is in.
    above = len(upper) + sum(z > 0 for z in sterols)
    below = len(heads) + len(sterols) - above
    return {'area': 2 * lx * ly / (above + below), 'area upper': lx * ly / above, 'area lower': lx * ly / below, 'luzzati': lz - len(water) / bulk if bulk else float('nan'),
            'phosphate': statistics.fmean(upper) - statistics.fmean(lower),
            'upper': above, 'lower': below, 'roughness': max(statistics.pstdev(upper), statistics.pstdev(lower)),
            'core water': sum(1 for z in water if z < 0.8)}


def average(values):
    """(mean, standard error from blocks or None)"""
    size = len(values) // BLOCKS
    if size < 2:
        return statistics.fmean(values), None
    blocks = [statistics.fmean(values[i * size:(i + 1) * size]) for i in range(BLOCKS)]
    return statistics.fmean(values), statistics.stdev(blocks) / math.sqrt(BLOCKS)


def analyse(folder, run, begin, gmx):
    text = Path(folder) / ('%s-frames-%d.gro' % (run, os.getpid()))
    try:
        done = subprocess.run([gmx, 'trjconv', '-f', run + '.xtc', '-s', run + '.tpr', '-b', '%g' % begin,
                               '-o', text.name], cwd=folder, input='System\n', text=True,
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        if done.returncode or not text.exists():
            raise ValueError('gmx trjconv failed: ' + done.stderr[-600:])
        with open(text) as stream:
            return [measure(box, beads) for _, box, beads in frames(stream)]
    finally:
        text.unlink(missing_ok=True)


def main():
    ap = argparse.ArgumentParser(description='Area per lipid and thickness of a Martini bilayer.')
    ap.add_argument('--dir', default='.')
    ap.add_argument('--run', default='production')
    ap.add_argument('--begin', type=float, default=0.0, help='ps left out at the start')
    ap.add_argument('--gmx', default=os.environ.get('GMX', 'gmx'))
    a = ap.parse_args()
    try:
        rows = analyse(a.dir, a.run, a.begin, a.gmx)
        if not rows:
            raise ValueError('no frames after %g ps' % a.begin)
    except (OSError, ValueError) as exc:
        print('martini_membrane: %s' % exc, file=sys.stderr)
        return 1
    print('frames %d' % len(rows))
    leaflets = [('area upper', 'area per lipid, upper leaflet, nm^2'), ('area lower', 'area per lipid, lower leaflet, nm^2')]
    uneven = any(r['upper'] != r['lower'] for r in rows)
    for key, label in (('area', 'area per lipid, nm^2'), *(leaflets if uneven else []), ('luzzati', 'thickness (Luzzati), nm'),
                       ('phosphate', 'thickness (PO4 to PO4), nm'), ('roughness', 'spread of PO4 heights, nm'),
                       ('core water', 'water beads within 0.8 nm of the middle')):
        mean, error = average([r[key] for r in rows])
        print('%-42s %8.4f%s' % (label, mean, '' if error is None else ' +- %.4f' % error))
    print('lipids in the leaflets, last frame: %d and %d' % (rows[-1]['upper'], rows[-1]['lower']))
    return 0


if __name__ == '__main__':
    sys.exit(main())
