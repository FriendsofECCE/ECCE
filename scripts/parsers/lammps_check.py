#!/usr/bin/env python3
"""The Input Checker's rules for a LAMMPS deck (verifyinput calls check())."""
import re


def reactive(lines, where, finding):
    """What LAMMPS either refuses late or runs with a wrong result."""
    def value(word):
        return lines[where[word] - 1].split()[1:2] if word in where else []
    if value('units') != ['real']:
        finding('BAD', where.get('units', 0), 'units', 'ReaxFF needs units real.')
    if not any(re.match(r'fix\s+\S+\s+\S+\s+(qeq/reaxff|acks2/reaxff|qtpie/reaxff)\b', l) for l in lines):
        finding('BAD', where['pair_style'], 'charges',
                'ReaxFF needs its charges at every step: there is no fix qeq/reaxff.')
    try:
        step = float((value('timestep') or ['0.25'])[0])
    except ValueError:
        step = 0.0
    if step > 0.5:
        finding('UNSURE', where['timestep'], 'time step',
                'A time step of {:g} fs is too long for ReaxFF; 0.1 to 0.25 fs is usual, 0.5 fs the most.'.format(step))
    for i, line in enumerate(lines, 1):
        if line.startswith('# no bond parameters:'):
            finding('UNSURE', i, 'interactions', 'The force field has no bond term for {}: '
                    'these atoms never bond to each other.'.format(line.split(':')[1].strip()))


METALS = ('eam', 'meam', 'tersoff', 'sw')


def metal(lines, where, finding):
    """A potential from a file fixes the units and the elements of the types."""
    def value(word, default):
        return (lines[where[word] - 1].split() + [default])[1] if word in where else default
    # These files are in eV and Angstrom; LAMMPS checks only files that say so.
    units = value('units', '')
    if units == 'real':
        finding('UNSURE', where['units'], 'units', 'Nearly every file of this kind is in metal units (eV); '
                'use real only if the file itself says so.')
    elif units != 'metal':
        finding('BAD', where.get('units', 0), 'units', 'This potential needs units metal.')
    rows = [(i, l.split('#')[0].split()) for i, l in enumerate(lines, 1) if re.match(r'pair_coeff\s', l)]
    types = next((int(l.split()[0]) for l in lines if re.match(r'\s*\d+\s+atom types\s*$', l)), 0)
    if not rows:
        finding('BAD', where['pair_style'], 'interactions', 'There is no pair_coeff command: no potential file is read.')
    elif rows[0][1][1:3] == ['*', '*'] and types:
        # For MEAM only the names after the parameter file belong to the types.
        words = rows[0][1][4:]
        if value('pair_style', '').startswith('meam'):
            at = next((k for k, w in enumerate(words) if w == 'NULL' or '.' in w), -1)
            words = words[at + 1:]
        if len(words) != types:
            finding('BAD', rows[0][0], 'interactions', 'pair_coeff names {} elements for {} atom types.'.format(len(words), types))
    elif types and len(rows) != types and rows[0][1][1:3] != ['*', '*']:
        finding('BAD', rows[0][0], 'interactions', '{} pair_coeff lines for {} atom types.'.format(len(rows), types))
    try:
        step = float(value('timestep', '0')) * (1000 if units == 'metal' else 1)
    except ValueError:
        step = 0.0
    light = any(re.match(r'\s*\d+\s+1\.0\d*\s+# H\b', l) for l in lines)
    if step > (0.5 if light else 3.0):
        finding('UNSURE', where['timestep'], 'time step', 'A time step of {:g} fs is long for {}.'.format(
            step, 'hydrogen; 0.5 fs is the most' if light else 'atoms in a solid or a melt; 1 to 2 fs is usual'))


def coefficients(data, title):
    """(index, last number) of each type in a coefficient section of the data."""
    at = next((i for i, line in enumerate(data) if line.split('#')[0].strip() == title), len(data))
    for i in range(at + 2, len(data)):
        words = data[i].split('#')[0].split()
        if not words:
            break
        try:
            yield i, float(words[-1])
        except ValueError:
            pass


def old_opc(data, start, finding):
    """The rigid OPC water of min.ff had O-H 0.8724 A with 109.47 degrees until ECCE 9.8 (#1497)."""
    if any(abs(r - 0.8724) < 1e-4 for _, r in coefficients(data, 'Bond Coeffs')):
        for i, angle in coefficients(data, 'Angle Coeffs'):
            if abs(angle - 109.4697) < 0.02:
                finding('UNSURE', start + i + 1, 'water', 'The OPC water has an H-O-H angle of 109.47 degrees; the model '
                        'has 103.6. Prepare the system again, and repeat runs made with it.')


def check(lines, told, finding):
    """LINES of the deck, TOLD atoms of the calculation (0: not known)."""
    where = {}
    for i, line in enumerate(lines, 1):
        words = line.split()
        if words and not line.startswith('#'):
            where.setdefault(words[0], i)
        if re.match(r'# ecce-data (begin|end)$', line.rstrip()):
            where[line.split()[2]] = i
    for word, what in (('units', 'units'), ('pair_style', 'interactions'), ('read_data', 'structure')):
        if word in where:
            finding('GOOD', where[word], what, lines[where[word] - 1].strip())
        else:
            finding('BAD', 0, what, 'There is no {} command.'.format(word))
    if 'run' not in where and 'minimize' not in where:
        finding('BAD', 0, 'run', 'There is no run or minimize command, so LAMMPS would do nothing.')
    if 'pair_style' in where and lines[where['pair_style'] - 1].split()[1:2] == ['reaxff']:
        reactive(lines, where, finding)
    if 'pair_style' in where and (lines[where['pair_style'] - 1].split() + [''])[1].split('/')[0] in METALS:
        metal(lines, where, finding)
    if not ('begin' in where and 'end' in where and where['begin'] < where['end']):
        finding('BAD', 0, 'structure', 'The atoms (between the lines "# ecce-data begin" and "# ecce-data end") are missing.')
        return
    if where.get('quit', len(lines)) > where['begin']:
        finding('BAD', where['begin'], 'structure', 'There is no quit line before the atoms, so LAMMPS would read them as commands.')
    data = lines[where['begin']:where['end'] - 1]
    old_opc(data, where['begin'], finding)
    head = next((int(l.split()[0]) for l in data if re.match(r'\s*\d+\s+atoms\s*$', l)), -1)
    start = next((i for i, l in enumerate(data) if re.match(r'Atoms\b', l)), len(data))
    rows, net = 0, 0.0
    column = 3 if 'full' in ''.join(data[start:start + 1]) else 2
    for line in data[start + 1:]:
        if re.match(r'\s*\d+(\s+[-+.\deE]+){5,}\s*(#.*)?$', line):
            rows += 1
            net += float(line.split()[column])
        elif line.strip():
            break
    if rows != head:
        finding('BAD', where['begin'] + start, 'geometry', 'The data says {} atoms and lists {}.'.format(head, rows))
    elif told and rows != told:
        finding('BAD', where['begin'] + start, 'geometry',
                'The data lists {} atoms; the calculation has {}.'.format(rows, told))
    else:
        finding('GOOD', where['begin'] + start, 'geometry', '{} atoms.'.format(rows))
    for i, line in enumerate(lines, 1):
        if line.startswith('# not as in GROMACS, '):
            finding('UNSURE', i, 'cutoffs', 'This differs from the GROMACS run in the folder: {}. Energies, '
                    'densities and pressures then differ too.'.format(line[len('# not as in GROMACS, '):].strip()))
        elif line.startswith('# not as asked, '):
            # a system built in ECCE that came out other than its settings said
            finding('UNSURE', i, 'system', line[len('# not as asked, '):].strip())
    if 'kspace_style' in where and abs(net) > 5e-3:
        finding('UNSURE', where['begin'] + start, 'charge',
                'The periodic cell has a net charge of {:.3f} e; LAMMPS runs it with a neutralising background.'.format(net))
