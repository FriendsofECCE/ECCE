#!/usr/bin/env python3
"""The Input Checker's rules for a LAMMPS deck (verifyinput calls check())."""
import re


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
    if not ('begin' in where and 'end' in where and where['begin'] < where['end']):
        finding('BAD', 0, 'structure', 'The atoms (between the lines "# ecce-data begin" and "# ecce-data end") are missing.')
        return
    if where.get('quit', len(lines)) > where['begin']:
        finding('BAD', where['begin'], 'structure', 'There is no quit line before the atoms, so LAMMPS would read them as commands.')
    data = lines[where['begin']:where['end'] - 1]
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
    if 'kspace_style' in where and abs(net) > 5e-3:
        finding('UNSURE', where['begin'] + start, 'charge',
                'The periodic cell has a net charge of {:.3f} e; LAMMPS runs it with a neutralising background.'.format(net))
