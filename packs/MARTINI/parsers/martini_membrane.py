#!/usr/bin/env python3
"""Area per lipid and thickness of a Martini bilayer from a GROMACS run.

    martini_membrane.py --dir RUN [--run production] [--begin PS]

The Luzzati thickness is the height of the box less the height the water would
fill at its density far from the bilayer; it is what the Martini 3 lipid
benchmark calls D_B.  Errors are from five blocks of the run.

MD Analysis imports this file (martini.mdanalysis): chosen(), offered() and result().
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


HEAD, TAIL, STEROL, WATER = 'head', 'tail', 'sterol', 'water'
STEROLS = {'CHOL', 'CHL', 'CHL1', 'CLR', 'ERG'}
WATERS = {'W', 'SW', 'TW', 'SOL', 'HOH', 'WAT', 'TIP3', 'TIP3P', 'TP3', 'TIP4', 'TIP4P', 'SPC', 'SPCE', 'OPC', 'OPC3'}


def bead_kind(residue, name):
    """What a Martini bead is for the analysis, or None."""
    if name == 'PO4':
        return HEAD
    if name == 'ROH':
        return STEROL
    if re.fullmatch(r'[CDT]\d[AB]', name):
        return TAIL
    return WATER if residue in ('W', 'SW', 'TW') else None


def molecule_kinds(atoms):
    """{place: kind} in one molecule, [(residue, name)].  All-atom lipids are known by
    their one phosphorus; the middle is then the mean of their carbons."""
    names = [name for _, name in atoms]
    kinds = {i: k for i, k in ((i, bead_kind(*atom)) for i, atom in enumerate(atoms)) if k}
    if HEAD in kinds.values() or STEROL in kinds.values() or atoms[0][0] in ('W', 'SW', 'TW'):
        return kinds
    if atoms[0][0] in WATERS:
        return {0: WATER}
    phosphorus = [i for i, n in enumerate(names) if re.fullmatch(r'P\d*', n)]
    if len(phosphorus) == 1 and len(atoms) > 40:
        return {**{i: TAIL for i, n in enumerate(names) if re.fullmatch(r'C\d+\w*', n)}, phosphorus[0]: HEAD}
    oxygen = [i for i, n in enumerate(names) if n.startswith('O')]
    if atoms[0][0] in STEROLS and len(oxygen) == 1:
        return {oxygen[0]: STEROL}
    return {}


def middle_of(tails, lz):
    """The mean on a circle: the bilayer may lie across the edge of the box."""
    turn = 2 * math.pi / lz
    return math.atan2(sum(math.sin(z * turn) for z in tails), sum(math.cos(z * turn) for z in tails)) / turn


def measure_kinds(box, beads):
    """area per lipid, thickness and leaflets of one frame; beads are (kind, z)."""
    lx, ly, lz = box
    of = {HEAD: [], TAIL: [], STEROL: [], WATER: []}
    for kind, z in beads:
        if kind:
            of[kind].append(z)
    middle = middle_of(of[TAIL], lz)

    def seen(z):
        z -= middle
        return z - lz * round(z / lz)
    heads, sterols = [seen(z) for z in of[HEAD]], [seen(z) for z in of[STEROL]]
    water = [abs(seen(z)) for z in of[WATER]]
    upper, lower = [z for z in heads if z > 0], [z for z in heads if z <= 0]
    if not upper or not lower:
        raise ValueError('the lipids form no two leaflets')
    bulk = sum(1 for z in water if z > lz / 2 - FAR) / (2 * FAR)
    # A sterol counts as a lipid of the leaflet its OH group is in.
    above = len(upper) + sum(z > 0 for z in sterols)
    below = len(heads) + len(sterols) - above
    return {'area': 2 * lx * ly / (above + below), 'area upper': lx * ly / above, 'area lower': lx * ly / below,
            'luzzati': lz - len(water) / bulk if bulk else float('nan'),
            'phosphate': statistics.fmean(upper) - statistics.fmean(lower),
            'upper': above, 'lower': below, 'roughness': max(statistics.pstdev(upper), statistics.pstdev(lower)),
            'core water': sum(1 for z in water if z < 0.8)}


def measure(box, beads):
    """The same for Martini beads (residue, bead, z)."""
    return measure_kinds(box, [(bead_kind(residue, name), z) for residue, name, z in beads])


# --- for the MD Analysis panel (martini.mdanalysis) ---------------------------

def chosen(atoms):
    """{atom number: kind} of the atoms this analysis needs of a run, from its atoms as
    (molecule number, molecule name, residue, atom), or {} if there are no lipids."""
    out, known, first = {}, {}, 0
    for i in range(1, len(atoms) + 1):
        if i < len(atoms) and atoms[i][0] == atoms[first][0]:
            continue
        one = tuple(atom[2:4] for atom in atoms[first:i])
        if one not in known:
            known[one] = molecule_kinds(one)
        out.update((first + k, kind) for k, kind in known[one].items())
        first = i
    kinds = list(out.values())
    return out if kinds.count(HEAD) >= 8 and TAIL in kinds else {}


def offered(kinds, box, heights):
    """Two leaflets across z in this frame?  Heads spread evenly, as in a vesicle, a micelle
    or a mixture that has not assembled, have a spread of 0.29 of the distance."""
    try:
        found = measure_kinds(box, list(zip(kinds.values(), heights)))
    except ValueError:
        return False
    return min(found['upper'], found['lower']) >= 4 and found['roughness'] < 0.2 * found['phosphate']


def result(atoms, kinds, frames, begin):
    """The curves over all frames, (ps, box, heights) one after the other; the means are
    the caller's, from `begin` (ps; None: a third of the run is left out)."""
    rows, times = [], []
    for time, box, heights in frames:
        rows.append(measure_kinds(box, list(zip(kinds.values(), heights))))
        times.append(time)
    if begin is None:
        begin = times[0] + (times[-1] - times[0]) / 3
    uneven = any(r['upper'] != r['lower'] for r in rows)
    columns = [('area', 'area per lipid', 'nm²')]
    if uneven:
        columns += [('area upper', 'area per lipid, upper leaflet', 'nm²'), ('area lower', 'area per lipid, lower leaflet', 'nm²')]
    areas = len(columns)
    if not any(math.isnan(r['luzzati']) for r in rows):
        columns.append(('luzzati', 'thickness', 'nm'))
    columns.append(('phosphate', 'distance between the phosphate groups', 'nm'))

    molecules, last = {}, None
    of_lipids = {atoms[i][1] for i, kind in kinds.items() if kind in (HEAD, STEROL)}
    size = {}
    for number, name, residue, _ in atoms:
        size[number] = size.get(number, 0) + 1
        if number != last:
            molecules[name] = molecules.get(name, 0) + 1
            last = number
            if residue in WATERS:
                size[number] = -10 ** 6
    others = sorted({name for number, name, _, _ in atoms if size[number] > 5} - of_lipids)
    notes = ['Lipids: %s; %d in the upper and %d in the lower leaflet in the last frame.'
             % (', '.join('%d %s' % (molecules[n], n) for n in molecules if n in of_lipids), rows[-1]['upper'], rows[-1]['lower']),
             'Area per lipid: twice the area of the box in x and y, over the number of lipids%s.'
             % (', sterols included' if STEROL in kinds.values() else '')]
    if columns[areas][0] == 'luzzati':
        notes.append('Thickness (Luzzati): the height of the box less the height the water would fill at its density '
                     'far from the membrane.')
    else:
        notes.append('No layer of water far from the membrane: only the distance between the phosphate groups is given.')
    if others:
        notes.append('%s also in the run and not counted as lipid; if in the membrane, the area per lipid is too large by the space taken.'
                     % ' and '.join(others))
    return {'begin': begin, 'times': times, 'x': {'name': 'time', 'unit': 'ns', 'values': [t / 1000 for t in times]},
            'series': [{'name': name, 'unit': unit, 'values': [r[key] for r in rows]} for key, name, unit in columns],
            'plots': [{'name': 'area per lipid', 'series': list(range(areas))},
                      {'name': 'thickness', 'series': list(range(areas, len(columns)))}],
            'notes': notes}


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
