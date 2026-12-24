#!/usr/bin/env python3
"""The potentials for metals and semiconductors that LAMMPS reads from files
(#1481): what a file covers, and the pair_style and pair_coeff that use it."""
import re
from itertools import product

import lammps_ml
from lammps_data import MASSES
from lammps_reaxff import PotentialError

STYLES = {
    'EAM': ('eam', 'eam/alloy', 'eam/fs'),
    'MEAM': ('meam',),
    'Tersoff': ('tersoff', 'tersoff/mod', 'tersoff/mod/c', 'tersoff/zbl'),
    'StillingerWeber': ('sw',),
    lammps_ml.THEORY: lammps_ml.STYLES,
}
TITLES = {'EAM': 'embedded atom (EAM)', 'MEAM': 'modified embedded atom (MEAM)',
          'Tersoff': 'Tersoff', 'StillingerWeber': 'Stillinger-Weber',
          lammps_ml.THEORY: 'machine-learned'}
SYMBOLS = """H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn Fe Co Ni Cu Zn Ga Ge As Se Br Kr
Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn Sb Te I Xe Cs Ba La Ce Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm Yb Lu
Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn Fr Ra Ac Th Pa U Np Pu""".split()


def header(text):
    """(unit style or None, paper or '') of the file's first line."""
    first = text.split('\n', 1)[0]
    units = re.search(r'UNITS:\s*(\S+)', first)
    paper = re.search(r'CITATION:\s*(.*?)\s*(?:COMMENT:.*)?$', first)
    paper = ' '.join(paper.group(1).split()).rstrip('. ') if paper else ''
    return units and units.group(1), '' if paper == 'Unknown' else paper


def symbol(z):
    if not 1 <= z <= len(SYMBOLS):
        raise PotentialError('it has the atomic number %d, which is no element' % z)
    return SYMBOLS[z - 1]


def elements_only(names):
    odd = [n for n in names if n.encode() not in MASSES]
    if odd:
        raise PotentialError("its '%s' is not an element" % odd[0])
    return names


def eam(text):
    """funcfl (one element), setfl (eam/alloy) or Finnis-Sinclair setfl (eam/fs).

    The two setfl forms differ only in the count of numbers: eam/fs has a
    density for each pair. LAMMPS given the wrong one reads shifted tables."""
    lines = text.splitlines()
    try:
        words = lines[3].split()
        if words[0].isdigit() and len(words) == int(words[0]) + 1 and words[1][0].isalpha():
            names = elements_only(words[1:])
            nrho, nr = int(lines[4].split()[0]), int(lines[4].split()[2])
            n, found = len(names), sum(len(l.split()) for l in lines[5:])
            base = n * (4 + nrho) + n * (n + 1) // 2 * nr
            style = {base + n * nr: 'eam/alloy', base + n * n * nr: 'eam/fs'}
            if n == 1:          # one element: the two forms are the same file
                style = {base + nr: 'eam/alloy'}
            if found not in style:
                raise PotentialError('it is cut short, or it is not an EAM file: %d numbers, %s expected' % (
                    found, ' or '.join(str(k) for k in style)))
            return style[found], names
        z = int(lines[1].split()[0])
        nrho, nr = int(lines[2].split()[0]), int(lines[2].split()[2])
        if sum(len(l.split()) for l in lines[3:]) < nrho + 2 * nr:
            raise PotentialError('it is cut short: fewer than %d numbers' % (nrho + 2 * nr))
        return 'eam', [symbol(z)]
    except (IndexError, ValueError):
        raise PotentialError('this is not an EAM file (funcfl, setfl or Finnis-Sinclair setfl)')


def triples(text):
    """{(e1, e2, e3): count of words of the entry} of a Tersoff or SW file."""
    words = ' '.join(l.split('#')[0] for l in text.splitlines()).split()
    starts = [i for i in range(len(words) - 2) if all(re.match(r'[A-Z][a-z]?$', w) for w in words[i:i + 3])]
    if not starts or starts[0] != 0:
        raise PotentialError('it has no lines of three elements and their parameters')
    ends = starts[1:] + [len(words)]
    return {tuple(words[a:a + 3]): b - a for a, b in zip(starts, ends)}


def three_body(text, name, theory):
    entries = triples(text)
    sizes = set(entries.values())
    if len(sizes) != 1:
        raise PotentialError('its entries do not all have the same number of parameters')
    size = sizes.pop()
    if theory == 'StillingerWeber':
        style = 'sw' if size == 14 else None
    else:
        # The modified form with c and the one with a ZBL core both have 21.
        style = {17: 'tersoff', 20: 'tersoff/mod', 21: 'tersoff/zbl' if 'zbl' in name.lower() else
                 'tersoff/mod/c' if 'modc' in name.lower() else None}.get(size)
    if not style:
        raise PotentialError('its entries of %d words are not a %s file%s' % (
            size, TITLES[theory], '; put zbl or modc in its name' if size == 21 and theory == 'Tersoff' else ''))
    names = elements_only(list(dict.fromkeys(e for t in entries for e in t)))
    return style, names, ['-'.join(t) for t in product(names, repeat=3) if t not in entries]


def library(text):
    """[(element, name in the library, reference lattice)] of a MEAM library."""
    # The first of two entries of one name is the one LAMMPS takes.
    found = {}
    for name, lattice, z in re.findall(r"(?m)^\s*'([^']+)'\s+'(\w+)'\s+\S+\s+(\d+)\s", text):
        name = name.strip()
        # library_2nn.meam gives every element the atomic number 1.
        if name in SYMBOLS or 1 <= int(z) <= len(SYMBOLS):
            found.setdefault(name, (name if name in SYMBOLS else symbol(int(z)), name, lattice))
    if not found:
        raise PotentialError('this is not a MEAM library file')
    return list(found.values())


def read(text, name, theory):
    """The entry of a file of the user's own."""
    if theory == lammps_ml.THEORY:
        return lammps_ml.read(text, name)
    units, paper = header(text)
    entry = {'file': name, 'missing': [], 'source': paper or 'no paper named in the file'}
    if theory == 'EAM':
        entry['pair_style'], entry['elements'] = eam(text)
    elif theory == 'MEAM':
        rows = library(text)
        entry.update(pair_style='meam', library=name, names=[[e, n] for e, n, _ in rows],
                     elements=[e for e, _, _ in rows])
        if len(set(entry['elements'])) != len(rows):
            raise PotentialError('it has several entries for one element; keep only the ones to use')
    else:
        entry['pair_style'], entry['elements'], entry['missing'] = three_body(text, name, theory)
    # Every EAM, MEAM, Tersoff and SW file known here is in eV and Angstrom.
    entry['units'] = units or 'metal'
    if entry['units'] not in ('metal', 'real'):
        raise PotentialError("its unit style '%s' is not metal or real" % entry['units'])
    return entry


def uncovered(entry, have):
    """What of the elements HAVE the file cannot describe, as text, or ''."""
    if entry['elements'] is None:       # a model only the compute machine can read
        return ''
    lost = [e for e in have if e not in entry['elements']]
    if lost:
        return 'has no parameters for %s (it has %s)' % (', '.join(lost), ', '.join(entry['elements']))
    if entry.get('single') and len(have) > 1:
        return 'describes one element at a time, not %s together' % ', '.join(have)
    lost = [t for t in entry.get('missing', []) if set(t.split('-')) <= set(have)]
    return 'has no entry for ' + ', '.join(lost) if lost else ''


def commands(entry, types):
    """(pair_style line, [pair_coeff lines]) for the elements of the types."""
    if entry['pair_style'] in lammps_ml.STYLES:
        return lammps_ml.commands(entry, types, [SYMBOLS.index(e) + 1 for e in types])
    if 'each' in entry:
        return 'pair_style eam', ['pair_coeff %d %d %s' % (i, i, entry['each'][e]) for i, e in enumerate(types, 1)]
    if entry['pair_style'] == 'eam':
        return 'pair_style eam', ['pair_coeff %d %d %s' % (i, i, entry['file']) for i, _ in enumerate(types, 1)]
    if entry['pair_style'] == 'meam':
        names = dict(entry['names'])
        parameters = entry.get('parameters')
        # Without a parameter file LAMMPS takes every name of the library asked
        # for as a type, and pairs of them get no parameters of their own.
        used = [n for _, n in entry['names']] if parameters else [names[e] for e in types]
        return 'pair_style meam', ['pair_coeff * * %s %s %s %s' % (
            entry['library'], ' '.join(used), parameters or 'NULL', ' '.join(names[e] for e in types))]
    return 'pair_style ' + entry['pair_style'], ['pair_coeff * * %s %s' % (entry['file'], ' '.join(types))]


def label(entry):
    """The entry's line in the dialog; what precedes the colon names it."""
    return '%s: %s (%s)' % (entry['file'], ' '.join(entry['elements']), entry['use'])
