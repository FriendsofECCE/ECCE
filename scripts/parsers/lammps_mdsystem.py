#!/usr/bin/env python3
"""Describe a LAMMPS run to ECCE's MD analyses: lammps_mdsystem.py deck [data] [--bonds] [--charges].

Prints units, time step, temperature and, per atom, type, element, mass and
molecule, from the deck and its data file (the part of ECCE's decks between the
ecce-data lines, or the file named by read_data). --bonds adds "bond ID ID" lines
(ecce-gmxanalysis reads them; mdanalysis does not); --charges adds "charge ID Q" lines
in e, from the Atoms section of the styles charge and full, for the ionic conductivity.
The format is in include/util/MdSystem.H.
It also runs inside the job, on any Python from 3.6."""
import os
import re
import sys

# style: (factors to nm, nm/ps and ps, LAMMPS' own default time step)
STYLES = {'real': (0.1, 100.0, 0.001, 1.0), 'metal': (0.1, 0.1, 1.0, 0.001), 'lj': (1.0, 1.0, 1.0, 0.005)}
# Columns of the molecule and type in the Atoms section, by atom style.
COLUMNS = {'atomic': (None, 1), 'charge': (None, 1), 'full': (1, 2), 'molecular': (1, 2), 'bond': (1, 2), 'angle': (1, 2)}
# Column of the charge, in the styles that have one.
CHARGE = {'charge': 2, 'full': 3}
WEIGHTS = {'H': 1.008, 'C': 12.011, 'N': 14.007, 'O': 15.999, 'F': 18.998, 'Na': 22.990, 'Mg': 24.305, 'Al': 26.982,
           'Si': 28.085, 'P': 30.974, 'S': 32.06, 'Cl': 35.45, 'Ar': 39.948, 'K': 39.098, 'Ca': 40.078, 'Ti': 47.867,
           'Mn': 54.938, 'Fe': 55.845, 'Zn': 65.38, 'He': 4.0026, 'Li': 6.94, 'Ne': 20.180, 'Kr': 83.798, 'Xe': 131.29}


def stop(why):
    sys.exit('lammps: ' + why)


def deck(lines):
    """The settings at the end of the deck."""
    found = dict(units='lj', style='atomic', step=None, fixes={}, elements=[], runs=False, data=None, mass={})
    for line in lines:
        w = line.split('#')[0].split()
        if not w:
            continue
        if w[0] == 'quit':
            break
        if w[0] == 'units':
            found['units'] = w[1]
        elif w[0] == 'atom_style':
            found['style'] = w[1]
        elif w[0] == 'timestep':
            found['step'] = float(w[1])
        elif w[0] == 'read_data':
            found['data'] = w[1]
        elif w[0] == 'mass' and w[1].isdigit():
            found['mass'][int(w[1])] = (float(w[2]), '')
        elif w[0] == 'run':
            found['runs'] = found['runs'] or w[1] != '0'
        elif w[0] == 'fix':
            found['fixes'][w[1]] = w[3:]
        elif w[0] == 'unfix':
            found['fixes'].pop(w[1], None)
        elif w[0] == 'dump_modify' and 'element' in w:
            found['elements'] = w[w.index('element') + 1:]
    return found


def temperature(fixes):
    """The temperature the thermostat holds; 0 without one, or when it ramps."""
    for words in fixes.values():
        try:
            if words[0] == 'langevin':
                return float(words[2])
            if words[0].startswith(('nvt', 'npt')) and 'temp' in words:
                start, end = (float(x) for x in words[words.index('temp') + 1:][:2])
                return end if start == end else 0.0
        except (IndexError, ValueError):
            stop('the temperature of the thermostat is not a number')
    return 0.0


def data(lines, style):
    """Masses with their labels, (id, type, molecule) of each atom, the bonds (id, id), and
    the charge of each atom by id ({} when the style has no charges)."""
    masses, atoms, bonds, charges, section = {}, [], [], {}, ''
    for line in lines[1:]:
        text, _, note = line.partition('#')
        w = text.split()
        if not w:
            continue
        if w[0][0].isalpha():
            section = ' '.join(w)
            if section == 'Atoms' and note.strip():
                style = note.split()[0]
            if section == 'Atoms' and style not in COLUMNS:
                stop("the atom style '%s' is not known here" % style)
        elif section == 'Masses':
            masses[int(w[0])] = (float(w[1]), note.split()[0] if note.split() else '')
        elif section == 'Atoms':
            mol, kind = COLUMNS[style]
            atoms.append((int(w[0]), int(w[kind]), int(w[mol]) if mol else 0))
            if style in CHARGE:
                charges[int(w[0])] = float(w[CHARGE[style]])
        elif section == 'Bonds' and len(w) >= 4:
            bonds.append((int(w[2]), int(w[3])))
    return masses, sorted(atoms), bonds, charges


def element(mass):
    near = min(WEIGHTS, key=lambda e: abs(WEIGHTS[e] - mass))
    return near if abs(WEIGHTS[near] - mass) < 0.02 * max(1.0, mass / 20) else 'X'


def formula(elements):
    order = sorted(set(elements), key=lambda e: (e != 'C', e))
    return ''.join(e + (str(elements.count(e)) if elements.count(e) > 1 else '') for e in order)


def describe(path, datafile=None, bonds=False, charges=False):
    with open(path, errors='replace') as handle:
        lines = handle.read().splitlines()
    run = deck(lines)
    if run['units'] not in STYLES:
        stop("no conversion for the unit style '%s'" % run['units'])
    if not run['runs']:
        stop('this run is a minimisation: it has no dynamics')
    reduced = run['units'] == 'lj'
    if '# ecce-data begin' in lines and not datafile:
        rows = lines[lines.index('# ecce-data begin') + 1:]
        rows = rows[:rows.index('# ecce-data end')] if '# ecce-data end' in rows else rows
    else:
        name = datafile or os.path.join(os.path.dirname(path), run['data'] or '')
        if not os.path.isfile(name):
            stop('the data file with the atoms is not here')
        with open(name, errors='replace') as handle:
            rows = handle.read().splitlines()
    masses, atoms, pairs, q = data(rows, run['style'])
    masses.update(run['mass'])
    if not atoms:
        stop('the data file has no atoms')
    length, velocity, time, step = STYLES[run['units']]
    out = ['ecce-mdsystem 1', 'units ' + ('reduced' if reduced else 'physical'), 'length %g' % length,
           'velocity %g' % velocity, 'time %g' % time, 'step %.10g' % ((run['step'] or step) * time)]
    if temperature(run['fixes']) > 0:
        out.append('temperature %.10g' % temperature(run['fixes']))
    symbol, label = {}, {}
    for kind, (mass, note) in masses.items():
        named = run['elements'][kind - 1] if len(run['elements']) >= kind else ''
        symbol[kind] = 'X' if reduced else named or element(mass)
        label[kind] = re.sub(r'\s', '', note) or (symbol[kind] if symbol[kind] != 'X' else 'type%d' % kind)
    # Two types of one label (say "O") must stay two groups.
    for kind in sorted(label):
        if [label[k] for k in label].count(label[kind]) > 1:
            label[kind] += '-%d' % kind
    # Martini molecules have names, not a formula; ECCE's deck lists them in the order of the molecule numbers.
    listed = next((line.split()[2:] for line in lines if line.startswith('# molecules: ')), [])
    given = [name for name, count in zip(listed[::2], listed[1::2]) for _ in range(int(count))]
    members = {}
    for ident, kind, mol in atoms:
        if kind not in masses:
            stop('atom type %d has no mass' % kind)
        members.setdefault(mol or -ident, []).append(kind)
    names, taken = {}, {}
    for mol, kinds in members.items():
        key = tuple(sorted(kinds))
        if key not in taken:
            name = label[key[0]] if len(key) == 1 else 'chain%d' % len(key) if reduced else formula([symbol[k] for k in key])
            same = sum(re.sub(r'-\d+$', '', n) == name for n in taken.values())
            taken[key] = name + ('-%d' % (same + 1) if same and len(key) > 1 else '')
        names[mol] = given[mol - 1] if 0 < mol <= len(given) else taken[key]
    for ident, kind, mol in atoms:
        out.append('atom %d %s %s %.10g %d %s' % (ident, label[kind], symbol[kind], masses[kind][0], mol or -ident, names[mol or -ident]))
    # Only on request: mdanalysis refuses a line it does not know.
    if bonds:
        out += ['bond %d %d' % pair for pair in pairs]
    if charges and len(q) == len(atoms):
        out += ['charge %d %.10g' % (ident, q[ident]) for ident, _, _ in atoms]
    return '\n'.join(out)


if __name__ == '__main__':
    given = [a for a in sys.argv[1:] if a not in ('--bonds', '--charges')]
    if not given:
        stop('usage: lammps_mdsystem.py deck [data] [--bonds] [--charges]')
    print(describe(*given[:2], bonds='--bonds' in sys.argv, charges='--charges' in sys.argv))
