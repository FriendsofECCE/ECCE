#!/usr/bin/env python3
"""GROMACS Prepare, source "Box of molecules": the amounts, the cube's edge and
the topology of one or two kinds of molecules.  gmx insert-molecules does the
packing in the job (gensub).

    gmx_box.py FILE     FILE holds the box keys as KEY=value lines; prints the
                        sentence the editor shows (status 1: what is wrong)

Keys: KIND1 KIND2   lj | water | salt | mol (KIND2 also none)
      AMOUNT        numbers (N1, N2) | fraction (N1 in all, X2 of kind 2)
      SIZEBY        density (RHO, g/cm3) | edge (EDGE, nm)
      ATOM1 ATOM2   for lj: name, sigma (nm), epsilon (kJ/mol), mass (g/mol)
      MOL1 MOL2     for mol: base64 of the .itp, a line =GRO=, and the .gro
"""

import base64
import math
import re
import sys

KEYS = ('KIND1', 'KIND2', 'AMOUNT', 'N1', 'N2', 'X2', 'SIZEBY', 'RHO', 'EDGE',
        'ATOM1', 'ATOM2', 'MOL1', 'MOL2')
DEFAULT = dict(KIND1='lj', KIND2='none', AMOUNT='numbers', N1='500', N2='10', X2='0.1',
               SIZEBY='density', RHO='1.40', EDGE='3.0', ATOM1='AR 0.3405 0.996 39.948',
               ATOM2='HE 0.2556 0.0845 4.0026', MOL1='', MOL2='')
PER_NM3 = 602.214076          # g/mol per nm3 at 1 g/cm3
WATER_MASS = 18.0154
ION_MASS = {'NA': 22.99, 'K': 39.0983, 'CL': 35.453}
ATOMIC_NUMBER = {'HE': 2, 'NE': 10, 'AR': 18, 'KR': 36, 'XE': 54, 'RN': 86}
WATERS = ('tip3p', 'tip4p', 'tip4pew', 'tip5p', 'tip5pe', 'tips3p', 'spc', 'spce')
MAX_ATOMS = 1000000
NUMBER = r'\d+(?:\.\d*)?(?:[eE][-+]?\d+)?|\.\d+(?:[eE][-+]?\d+)?'


class BoxError(Exception):
    pass


def number(text, what, zero=False):
    if not re.fullmatch(NUMBER, text.strip()) or not math.isfinite(float(text)):
        raise BoxError(what + ' must be a number.')
    value = float(text)
    if value < 0 or (value == 0 and not zero):
        raise BoxError(what + ' must be above 0.')
    return value


def count(text, what):
    if not re.fullmatch(r'\d{1,7}', text.strip()) or int(text) < 1:
        raise BoxError(what + ' must be a whole number, 1 or more.')
    return int(text)


def gro(name, atoms):
    """One molecule in a .gro file; atoms are (name, x, y, z) in nm."""
    lines = [name, str(len(atoms))]
    for i, (atom, x, y, z) in enumerate(atoms):
        lines.append('%5d%-5s%5s%5d%8.3f%8.3f%8.3f' % (1, name[:5], atom[:5], (i + 1) % 100000, x, y, z))
    return lines + ['   0.00000   0.00000   0.00000']


def water_atoms(model):
    bond, angle = (0.1, 109.47) if model in ('spc', 'spce') else (0.09572, 104.52)
    half = math.radians(angle / 2)
    x, y = bond * math.sin(half), bond * math.cos(half)
    atoms = [('OW', 0, 0, 0), ('HW1', x, y, 0), ('HW2', -x, y, 0)]
    if model.startswith('tip4p'):
        atoms.append(('MW', 0, 0.015 if model == 'tip4p' else 0.0125, 0))
    elif model.startswith('tip5p'):
        lone = math.radians(109.47 / 2)
        y, z = -0.07 * math.cos(lone), 0.07 * math.sin(lone)
        atoms += [('LP1', 0, y, z), ('LP2', 0, y, -z)]
    return atoms


def lj_kind(text, comb, which):
    fields = text.split()
    if len(fields) != 4 or not re.fullmatch(r'[A-Za-z][A-Za-z0-9]{0,3}', fields[0]):
        raise BoxError('Atom ' + which + ' needs a name (up to 4 letters or digits), σ, ε and a mass.')
    name = fields[0].upper()
    sigma = number(fields[1], 'σ of ' + name)
    eps = number(fields[2], 'ε of ' + name, zero=True)
    mass = number(fields[3], 'The mass of ' + name)
    if sigma > 2:
        raise BoxError('σ of %s is %g nm; give it in nm (argon has 0.34 nm).' % (name, sigma))
    v, w = (4 * eps * sigma ** 6, 4 * eps * sigma ** 12) if comb == 1 else (sigma, eps)
    # its own type name, so that it never replaces a type of the force field
    types = ['LJ_%s %d %g 0.0 A %.8g %.8g' % (name, ATOMIC_NUMBER.get(name, 0), mass, v, w)]
    top = ['[ moleculetype ]', name + ' 1', '[ atoms ]', '1 LJ_%s 1 %s %s 1 0.0 %g' % (name, name, name, mass)]
    # atoms start at least 0.8 sigma apart: close enough to pack a liquid at random
    return dict(name=name, mass=mass, types=[('atomtypes', types)], top=top, atoms=1,
                gro=gro(name, [(name, 0, 0, 0)]), radius=0.4 * sigma, order=2, charge=0.0)


def user_kind(blob, which):
    if not blob:
        raise BoxError('Choose the topology (.itp) and the structure (.gro) of molecule %s.' % which)
    try:
        text = base64.b64decode(blob, validate=True).decode('utf-8', 'replace')
        itp, structure = text.replace('\r', '').split('\n=GRO=\n')
    except ValueError:
        raise BoxError('The files of molecule %s are not readable; choose them again.' % which)
    sections, skip = [], 0
    for line in itp.split('\n'):
        line = line.split(';')[0].strip()
        if not line:
            continue
        if skip:                              # inside #ifdef POSRES
            skip += line.startswith('#if')
            skip -= line.startswith('#endif')
            continue
        if re.match(r'#ifdef\s+\w*POSRES', line):
            skip = 1
            continue
        if line.startswith('#include'):
            if '.ff/' in line:                # the force field is chosen in the editor
                continue
            raise BoxError('The topology of molecule %s includes another file (%s). Give one .itp file '
                           'that holds the whole molecule.' % (which, line.split(None, 1)[-1]))
        head = re.match(r'\[\s*(\w+)\s*\]', line)
        if head:
            sections.append((head.group(1), []))
        elif sections:
            sections[-1][1].append(line)
        elif not line.startswith('#'):
            raise BoxError('The topology of molecule %s does not start with a [ section ].' % which)
    names = [s for s, _ in sections]
    if names.count('moleculetype') != 1 or 'atoms' not in names:
        raise BoxError('The topology of molecule %s must describe one molecule ([ moleculetype ] and '
                       '[ atoms ] once); it has %d.' % (which, names.count('moleculetype')))
    first = names.index('moleculetype')
    types = [s for s in sections[:first] if s[0] not in ('defaults', 'system', 'molecules')]
    body = [s for s in sections[first:] if s[0] not in ('system', 'molecules')]
    if not body[0][1]:
        raise BoxError('The topology of molecule %s gives it no name.' % which)
    name = body[0][1][0].split()[0]
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_+-]*', name):
        raise BoxError('The molecule name %s has characters GROMACS Prepare cannot use.' % name)
    type_mass = {}
    for section, lines in types:
        for f in (l.split() for l in lines if section == 'atomtypes'):
            if len(f) >= 6:
                type_mass[f[0]] = f[-5]
    atoms = [l.split() for l in dict(body)['atoms'] if not l.startswith('#')]
    mass = charge = 0.0
    try:
        for f in atoms:
            charge += float(f[6]) if len(f) > 6 else 0
            mass += float(f[7] if len(f) > 7 else type_mass[f[1]])
    except (KeyError, ValueError, IndexError):
        raise BoxError('The topology of %s has no mass for every atom; add the mass column in [ atoms ].' % name)
    if mass <= 0:
        raise BoxError('The masses in the topology of %s are 0.' % name)
    lines = structure.split('\n')
    try:
        n = int(lines[1])
        xyz = []
        for line in lines[2:2 + n]:
            # the spacing of the decimal points tells the width of a column
            dots = [i for i, c in enumerate(line) if c == '.' and i >= 20]
            width = dots[1] - dots[0]
            xyz.append([float(line[20 + k * width:20 + (k + 1) * width]) for k in range(3)])
        if len(xyz) != n:
            raise ValueError
    except (ValueError, IndexError):
        raise BoxError('The structure of %s is not a .gro file.' % name)
    if n != len(atoms):
        raise BoxError('The topology of %s has %d atoms and its .gro file %d.' % (name, len(atoms), n))
    top = []
    for section, lines in body:
        top += ['[ ' + section + ' ]'] + lines
    return dict(name=name, mass=mass, types=types, top=top, atoms=n, radius=0, order=1, charge=charge,
                gro=gro(atoms[0][3], [(f[4], *p) for f, p in zip(atoms, xyz)]))


def build(keys, ff='amber99sb-ildn', water='spce', pion='NA', nion='CL'):
    """The species to insert, the edge (nm) and the topology's lines."""
    k = dict(DEFAULT)
    k.update((key, value.strip()) for key, value in keys.items() if value.strip())
    kinds = [k['KIND1']] + ([k['KIND2']] if k['KIND2'] != 'none' else [])
    # Alone, Lennard-Jones kinds have a [ defaults ] of their own (rule 2: σ and ε);
    # beside a force field they are written as that force field reads them.
    comb = 1 if ff.startswith('gromos') and any(kind != 'lj' for kind in kinds) else 2
    for kind in kinds:
        if kind not in ('lj', 'water', 'salt', 'mol'):
            raise BoxError(kind + ' is not a kind of molecule (lj, water, salt, mol).')
    if len(kinds) == 2 and kinds[0] == kinds[1] and kinds[0] in ('water', 'salt'):
        raise BoxError('Both kinds are the same; choose None for the second.')
    if len(kinds) == 2 and k['AMOUNT'] == 'fraction':
        total = count(k['N1'], 'The total number')
        x = number(k['X2'], 'The mole fraction', zero=True)
        second = int(total * x + 0.5)
        if not 0 < second < total:
            raise BoxError('A mole fraction of %g in %d molecules leaves one kind empty.' % (x, total))
        numbers = [total - second, second]
    else:
        numbers = [count(k['N%d' % (i + 1)], 'The number of kind %d' % (i + 1)) for i in range(len(kinds))]
    species = []
    for i, (kind, n) in enumerate(zip(kinds, numbers)):
        which = str(i + 1)
        if kind == 'lj':
            new = [lj_kind(k['ATOM' + which], comb, which)]
        elif kind == 'mol':
            new = [user_kind(k['MOL' + which], which)]
        elif kind == 'water':
            if water not in WATERS:
                raise BoxError('The water model ' + water + ' is not available for this source.')
            new = [dict(name='SOL', mass=WATER_MASS, types=[], order=3, radius=0, charge=0.0,
                        top=['#include "%s.ff/%s.itp"' % (ff, water)], gro=gro('SOL', water_atoms(water)),
                        atoms=len(water_atoms(water)))]
        else:
            for ion in (pion, nion):
                if ion not in ION_MASS:
                    raise BoxError('The ion ' + ion + ' is not available for this source.')
            new = [dict(name=ion, mass=ION_MASS[ion], types=[], order=0, radius=0, atoms=1, charge=q,
                        top=['#include "%s.ff/ions.itp"' % ff] if q > 0 else [], gro=gro(ion, [(ion, 0, 0, 0)]))
                   for ion, q in ((pion, 1.0), (nion, -1.0))]
        species += [dict(s, n=n) for s in new]
    names = [s['name'] for s in species]
    for name in names:
        if names.count(name) > 1:
            raise BoxError('Two kinds have the same name, ' + name + '; give one another name.')
    if sum(s['n'] * s['atoms'] for s in species) > MAX_ATOMS:
        raise BoxError('The box would hold more than %d atoms.' % MAX_ATOMS)
    # water last: it is the smallest and fills what the others leave
    species.sort(key=lambda s: s['order'])
    mass = sum(s['n'] * s['mass'] for s in species)
    if k['SIZEBY'] == 'edge':
        edge = number(k['EDGE'], 'The box edge')
    else:
        edge = (mass / PER_NM3 / number(k['RHO'], 'The density')) ** (1 / 3)
    # gro and editconf keep three decimals or five; the density is that of this edge
    edge = round(edge, 5)
    if edge < 0.5:
        raise BoxError('The box edge would be %.3f nm, smaller than a molecule needs; use more molecules.' % edge)
    if edge > 1000:
        raise BoxError('The box edge would be %.0f nm; GROMACS files hold up to 999 nm.' % edge)
    top = []
    if all(kind == 'lj' for kind in kinds):
        top += ['[ defaults ]', '1 2 no 1.0 1.0']
    else:
        top.append('#include "%s.ff/forcefield.itp"' % ff)
    seen = set()
    for s in species:
        for section, lines in s['types']:
            fresh = [l for l in lines if section != 'atomtypes' or l.split()[0] not in seen]
            seen.update(l.split()[0] for l in lines if section == 'atomtypes')
            top += ['[ ' + section + ' ]'] + fresh
    for s in species:
        top += s['top']
    return species, edge, mass / PER_NM3 / edge ** 3, top


def summary(species, edge, rho):
    text = ', '.join('%d %s' % (s['n'], 'water' if s['name'] == 'SOL' else s['name']) for s in species)
    text += ' in a cube of %.3f nm: %.4g g/cm³.' % (edge, rho)
    if edge < 2.0:
        text += ' A cut-off must be below half the edge (%.2f nm): use more molecules, or a shorter cut-off.' % (edge / 2)
    charge = sum(s['n'] * s['charge'] for s in species)
    if abs(charge) > 0.01:
        text += ' The net charge is %+.3g e.' % charge
    return text


def recipe(species, edge, rho, top):
    """The recipe lines gensub's job script reads back."""
    lines = ['EDGE=%.5f' % edge, 'NOTE=' + summary(species, edge, rho)]
    lines += ['TOP=' + l for l in top]
    for i, s in enumerate(species):
        lines.append('MOL=%d %s %d %.4f' % (i + 1, s['name'], s['n'], s['radius']))
        lines += ['GRO=%d %s' % (i + 1, l) for l in s['gro']]
    return lines


def main(path):
    keys = {}
    with open(path, encoding='utf-8') as f:
        for line in f:
            key, _, value = line.rstrip('\n').partition('=')
            keys[key] = value
    ions = dict(ff=keys.pop('FF', ''), water=keys.pop('WATER', ''), pion=keys.pop('PNAME', ''),
                nion=keys.pop('NNAME', ''))
    out = sys.stdout.buffer
    try:
        species, edge, rho, _ = build(keys, **{k: v for k, v in ions.items() if v})
    except BoxError as e:
        out.write((str(e) + '\n').encode('utf-8'))
        return 1
    out.write((summary(species, edge, rho) + '\n').encode('utf-8'))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1]))
