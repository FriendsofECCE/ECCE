#!/usr/bin/env python3
"""A coarse-grained GROMACS system as ECCE's beads: chemsys.mvm text from the
topology and the structure.  Reads the topology itself, as gmx need not be here.
"""
import os
import re
import sys

import md_structure
from md_forcefield import share_folders, shipped_library

# Beads of a mapping of two to four heavy atoms; no element has one of these masses.
MASSES = (36, 45, 54, 72)
MARK = '; ECCE-BEADS: the particles are coarse-grained beads'


def library(name, path):
    """An include that is not beside its file: with the topology, or GROMACS's own."""
    data = os.environ.get('GMXDATA')
    dirs = [os.path.dirname(path), os.environ.get('GMXLIB'), data and os.path.join(data, 'top')]
    dirs += [str(d) for d in share_folders() + shipped_library()]
    return next((f for f in (os.path.join(d, name) for d in dirs if d is not None) if os.path.isfile(f)), None)


def preprocessed(path, defined, depth=0, missing=None, top=None):
    """(section, fields) of the lines of a topology, with what it includes.
    With a list, missing gets the includes that are nowhere on this computer."""
    top = top or path
    keep, section = [], ''
    with open(path, encoding='latin-1') as f:
        text = re.sub(r'\\[ \t]*\r?\n', ' ', f.read())
    for line in text.splitlines():
        line = line.split(';')[0].strip()
        word = line.split()
        if line.startswith('#'):
            word = line[1:].split()
            name = word[1] if len(word) > 1 else ''
            if word[:1] in (['ifdef'], ['ifndef']):
                keep.append((name in defined) == (word[0] == 'ifdef'))
            elif word[:1] == ['else'] and keep:
                keep[-1] = not keep[-1]
            elif word[:1] == ['endif'] and keep:
                keep.pop()
            elif not all(keep):
                continue
            elif word[:1] == ['define']:
                defined.add(name)
            elif word[:1] == ['undef']:
                defined.discard(name)
            elif word[:1] == ['include'] and depth < 20:
                other = os.path.join(os.path.dirname(path), name.strip('"<>'))
                if missing is not None and not os.path.isfile(other):
                    other = library(name.strip('"<>'), top) or ''
                    if not other:
                        missing.append(name.strip('"<>'))
                if os.path.isfile(other):
                    # A section goes on after an #include that opens none.
                    for section, row in preprocessed(other, defined, depth + 1, missing, top):
                        yield section, row
        elif word and all(keep):
            head = re.match(r'\[\s*(\w+)\s*\]', line)
            if head:
                section = head[1]
            else:
                yield section, word


def system(top, defined=()):
    """({type: (radius in Angstrom, mass)}, [(type, molecule count from 0)], bonds)
    of a topology whose particles are all beads, else None."""
    types, sigma, molecules, content, rule = {}, {}, {}, [], 2
    name, mol, shared = '', None, set()
    for section, w in preprocessed(top, set(defined)):
        if section == 'defaults':
            rule = int(w[1])
        elif section == 'atomtypes':
            # name [bonded type] [atomic number] mass charge particle v w
            types[w[0]] = float(w[-5])
            sigma.setdefault(w[0], size(rule, w[-2], w[-1]))
        elif section == 'nonbond_params' and w[0] == w[1]:
            sigma[w[0]] = size(rule, w[3], w[4])
        elif section == 'moleculetype':
            name, mol = w[0], molecules.setdefault(w[0], ([], set()))
        elif section == 'atoms':
            mol[0].append((w[1], float(w[7]) if len(w) > 7 else types.get(w[1], -1)))
        elif section in ('bonds', 'constraints'):
            # These two function types are distances, not chemical bonds.
            if w[2] != ('6' if section == 'bonds' else '2'):
                mol[1].add((min(int(w[0]), int(w[1])), max(int(w[0]), int(w[1]))))
        elif section.startswith('virtual_sites'):
            shared.add(name)
            mol[1].add(tuple(sorted((int(w[0]), leader(section, w)))))
        elif section == 'molecules':
            content.append((w[0], int(w[1])))
    kinds, beads, bonds, number = {}, [], [], 0
    for name, count in content:
        if name not in molecules:
            return None
        atoms, pairs = molecules[name]
        for kind, mass in atoms:
            # The beads that place virtual sites carry their masses too (cholesterol),
            # and Martini 3 gives its chloride bead the mass of the ion.
            if name in shared or types.get(kind) in MASSES:
                mass = types.get(kind, -1)
            if mass and mass not in MASSES:
                return None
            # A virtual site without a size is drawn as the smallest bead.
            kinds.setdefault(kind, (round(sigma.get(kind, 0) * 5, 3) or 1.7, mass))
        for _ in range(count):
            bonds += [(len(beads) + i, len(beads) + j) for i, j in sorted(pairs)]
            beads += [(kind, number) for kind, _ in atoms]
            number += 1
    return (kinds, beads, bonds) if any(mass for _, mass in kinds.values()) else None


def leader(section, w):
    """The bead that places most of a virtual site; the site is drawn joined to it."""
    if section == 'virtual_sitesn':
        return int(w[2])
    count = int(section[-1])
    a = [float(x) for x in w[count + 2:]]
    if section == 'virtual_sites3' and w[4] in ('1', '4'):
        return max(zip((1 - a[0] - a[1], a[0], a[1]), (int(x) for x in w[1:4])))[1]
    return int(w[1])


def size(rule, v, w):
    """sigma (nm) of a pair, given as C6 and C12 with combination rule 1."""
    v, w = float(v), float(w)
    if rule != 1:
        return abs(v)
    return (w / v) ** (1 / 6) if v > 0 and w > 0 else 0.0


def read_gro(path):
    """(positions, three box vectors), in Angstrom."""
    with open(path, encoding='latin-1') as f:
        lines = f.read().splitlines()
    count = int(lines[1])
    # The distance of the decimal points is the width of a column.
    dots = [i for i, c in enumerate(lines[2]) if c == '.' and i >= 20]
    wide = dots[1] - dots[0]
    atoms = [[10 * float(line[20 + k * wide:20 + (k + 1) * wide]) for k in range(3)] for line in lines[2:2 + count]]
    b = [10 * float(x) for x in lines[2 + count].split()] + [0.0] * 6
    return atoms, [[b[0], b[3], b[4]], [b[5], b[1], b[6]], [b[7], b[8], b[2]]]


def whole(atoms, box, bonds):
    """Moves the atoms so that no bond crosses the box."""
    near = {}
    for i, j in bonds:
        near.setdefault(i - 1, []).append(j - 1)
        near.setdefault(j - 1, []).append(i - 1)
    seen = set()
    for first in near:
        todo = [] if first in seen else [first]
        seen.add(first)
        while todo:
            i = todo.pop()
            for j in near[i]:
                if j in seen:
                    continue
                seen.add(j)
                todo.append(j)
                for k in (2, 1, 0):         # c first, as it may lean over a and b
                    turns = round((atoms[j][k] - atoms[i][k]) / box[k][k]) if box[k][k] else 0
                    atoms[j] = [x - turns * v for x, v in zip(atoms[j], box[k])]


def mdp_defines(mdp):
    with open(mdp, encoding='latin-1') as f:
        found = re.findall(r'^\s*define\s*=([^;\n]*)', f.read(), re.M)
    return [w[2:].split('=')[0] for line in found for w in line.split() if w.startswith('-D')]


def structure(top, gro, mdp=None):
    """chemsys.mvm text, or None for a system that is not made of beads."""
    try:
        made = system(top, mdp_defines(mdp) if mdp else ())
        if not made:
            return None
        atoms, box = read_gro(gro)
    except (OSError, ValueError, IndexError, TypeError, ZeroDivisionError):
        return None                         # grompp says what is wrong with it
    kinds, beads, bonds = made
    if len(atoms) != len(beads):
        return None
    whole(atoms, box, bonds)
    names = list(kinds)
    lines = ['%g %g %s %s' % (kinds[n] + (md_structure.beadColour(n), n)) for n in names]
    return md_structure.mvm('coarse-grained system', box, [('X', r) for r in atoms], bonds, lines,
                            [names.index(k) + 1 for k, _ in beads], '')


def mark(mdp, beads):
    """The job script and so the parser know from the run input that it is of beads."""
    with open(mdp, encoding='latin-1', newline='') as f:
        text = f.read()
    new = re.sub(r'(?m)^; ECCE-BEADS.*\n?', '', text)
    if beads:
        new += ('' if new.endswith('\n') else '\n') + MARK + '\n'
    if new != text:
        with open(mdp, 'w', encoding='latin-1', newline='') as f:
            f.write(new)


def main(args):
    """gmx_beads.py TOPOL.TOP CONF.GRO OUT.MVM: writes OUT.MVM if the system is of beads."""
    text = structure(args[0], args[1])
    if text:
        with open(args[2], 'w', encoding='latin-1', newline='') as f:
            f.write(text)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
