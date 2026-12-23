#!/usr/bin/env python3
"""ReaxFF force field files for ai.lammps: which elements a file can bond."""
import json
import os
from itertools import combinations_with_replacement

LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lammps_potentials.json')
CHOOSE, OWN = 'choose one', 'my own file'


class PotentialError(Exception):
    pass


def known(styles=('reaxff',)):
    """{file name: entry} of the files of these pair styles that LAMMPS itself
    distributes; ReaxFF's unless told otherwise."""
    with open(LIST, encoding='utf-8') as handle:
        return {e['file']: e for e in json.load(handle) if e['pair_style'] in styles}


def read(text):
    """The entry of a force field file: elements, no_bond, lgvdw, source.

    A file can list an element and have no bond parameters for it (S in
    ffield.reax.lg): LAMMPS runs it and the atom never bonds, so such an
    element does not count as covered. no_bond has the pairs of covered
    elements that lack a bond term."""
    lines = text.splitlines()
    try:
        at = 2 + int(lines[1].split()[0])
        count = int(lines[at].split()[0])
        at += 4
        starts, names = [], []
        while len(names) < count:
            words = lines[at].split()
            if words and words[0][0].isalpha():
                starts.append(at)
                names.append(words[0].capitalize())
            at += 1
        while not lines[at].split()[1:2] or not lines[at].split()[0].isdigit() or 'ond' not in lines[at]:
            at += 1
        bonds = set()
        for i in range(int(lines[at].split()[0])):
            one, two = lines[at + 2 + 2 * i].split()[:2]
            bonds.add(frozenset((names[int(one) - 1], names[int(two) - 1])))
    except (IndexError, ValueError):
        raise PotentialError('this is not a ReaxFF force field file')
    covered = [n for n in names if n != 'X' and any(n in b for b in bonds)]
    return {
        'elements': covered,
        'no_bond': ['-'.join(p) for p in combinations_with_replacement(covered, 2) if frozenset(p) not in bonds],
        # The low-gradient dispersion adds a fifth line to every atom.
        'lgvdw': len(starts) > 1 and starts[1] - starts[0] == 5,
        'source': lines[0].strip(),
    }


def label(entry):
    """The entry's line in the dialog; its first word is the file name."""
    return '%s: %s (%s)' % (entry['file'], ' '.join(entry['elements']), entry['use'])
