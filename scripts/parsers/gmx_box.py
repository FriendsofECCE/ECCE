#!/usr/bin/env python3
"""GROMACS Prepare, source "Box of molecules": the amounts, the cube's edge and
the topology of one or two kinds of molecules, and the packing (pack()), done
at launch so that the job gets the coordinates and needs no insert-molecules.

    gmx_box.py FILE     FILE holds the box keys as KEY=value lines; prints the
                        sentence the editor shows (status 1: what is wrong)

Keys: KIND1 KIND2   lj | water | salt | mol (KIND2 also none); KIND1 also
                    ice | crystal, built in place, for which only CELLS, GAP and
                    VACUUM count
      AMOUNT        numbers (N1, N2) | fraction (N1 in all, X2 of kind 2)
      SIZEBY        density (RHO, g/cm3) | edge (EDGE, nm)
      CELLS         "a b c": unit cells of the ice or the salt crystal
      GAP           water on every side of the salt crystal, nm (0: none)
      VACUUM        empty space added along z, nm (0: none)
      ATOM1 ATOM2   for lj: name, sigma (nm), epsilon (kJ/mol), mass (g/mol)
      MOL1 MOL2     for mol: base64 of the .itp, a line =GRO=, and the .gro
"""

import base64
import math
import random
import re
import sys

import gmx_crystal

KEYS = ('KIND1', 'KIND2', 'AMOUNT', 'N1', 'N2', 'X2', 'SIZEBY', 'RHO', 'EDGE',
        'CELLS', 'GAP', 'VACUUM', 'ATOM1', 'ATOM2', 'MOL1', 'MOL2')
DEFAULT = dict(KIND1='lj', KIND2='none', AMOUNT='numbers', N1='500', N2='10', X2='0.1',
               SIZEBY='density', RHO='1.40', EDGE='3.0',
               CELLS='5 4 4', GAP='1.0', VACUUM='0', ATOM1='AR 0.3405 0.996 39.948',
               ATOM2='HE 0.2556 0.0845 4.0026', MOL1='', MOL2='')
PER_NM3 = 602.214076          # g/mol per nm3 at 1 g/cm3
WATER_MASS = 18.0154
ION_MASS = {'NA': 22.99, 'K': 39.0983, 'CL': 35.453}
ATOMIC_NUMBER = {'HE': 2, 'NE': 10, 'AR': 18, 'KR': 36, 'XE': 54, 'RN': 86}
WATERS = ('tip3p', 'tip4p', 'tip4pew', 'tip5p', 'tip5pe', 'tips3p', 'spc', 'spce', 'tip4pice')
# J. L. F. Abascal et al., J. Chem. Phys. 122, 234511 (2005): σ and ε of O, the
# charge of H.  No force field of GROMACS has it, so the topology holds it whole.
TIP4PICE = (0.31668, 0.88216, 0.5897)
ICE_DENSITY = 0.92
SALT_CELL = {('NA', 'CL'): 0.5640, ('K', 'CL'): 0.6293}     # nm, 25 °C
MAX_ATOMS = 1000000
MAX_EDGE = 999                # nm; the columns of a .gro run together at 1000
MAX_PLACED = 100000           # these travel in the recipe
# Above MAX_PLACED atoms the job packs with gmx insert-molecules, as recipes
# written before packing moved to the client still do.
PACK_SEED = 1548
CONTACT = 0.075               # nm, half the closest approach of two atoms with no radius of their own
PACK_TRIES = 400              # placements tried for one molecule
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
        atoms.append(('MW', 0, {'tip4p': 0.015, 'tip4pice': 0.01577}.get(model, 0.0125), 0))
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
    v, w = well(sigma, eps, comb)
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


def well(sigma, eps, comb):
    """The two numbers of [ atomtypes ] under a force field's combination rule."""
    return (4 * eps * sigma ** 6, 4 * eps * sigma ** 12) if comb == 1 else (sigma, eps)


def tip4pice(comb):
    """The atom types and the molecule type of TIP4P/Ice."""
    sigma, eps, q = TIP4PICE
    types = ['OW_ice 8 15.9994 0.0 A %.8g %.8g' % well(sigma, eps, comb),
             'HW_ice 1 1.008 0.0 A 0.0 0.0', 'MW_ice 0 0.0 0.0 D 0.0 0.0']
    top = ['[ moleculetype ]', 'SOL 2', '[ atoms ]', '1 OW_ice 1 SOL OW 1 0.0 15.9994',
           '2 HW_ice 1 SOL HW1 1 %g 1.008' % q, '3 HW_ice 1 SOL HW2 1 %g 1.008' % q,
           '4 MW_ice 1 SOL MW 1 %g 0.0' % (-2 * q),
           '#ifndef FLEXIBLE', '[ settles ]', '1 1 0.09572 0.15139', '#else',
           '[ bonds ]', '1 2 1 0.09572 502416.0', '1 3 1 0.09572 502416.0',
           '[ angles ]', '2 1 3 1 104.52 628.02', '#endif',
           # M at 0.01577 nm from O on the bisector
           '[ virtual_sites3 ]', '4 1 2 3 1 0.134583 0.134583',
           '[ exclusions ]', '1 2 3 4', '2 1 3 4', '3 1 2 4', '4 1 2 3']
    return dict(types=[('atomtypes', types)], top=top)


def water_kind(water, ff, comb):
    if water not in WATERS:
        raise BoxError('The water model ' + water + ' is not available for this source.')
    atoms = water_atoms(water)
    s = dict(name='SOL', mass=WATER_MASS, types=[], order=3, radius=0, charge=0.0,
             top=['#include "%s.ff/%s.itp"' % (ff, water)], gro=gro('SOL', atoms), atoms=len(atoms))
    if water == 'tip4pice':
        s.update(tip4pice(comb))
    return s


def salt_kinds(ions, ff):
    for ion in ions:
        if ion not in ION_MASS:
            raise BoxError('The ion ' + ion + ' is not available for this source.')
    return [dict(name=ion, mass=ION_MASS[ion], types=[], order=0, radius=0, atoms=1, charge=q,
                 top=['#include "%s.ff/ions.itp"' % ff] if q > 0 else [], gro=gro(ion, [(ion, 0, 0, 0)]))
            for ion, q in zip(ions, (1.0, -1.0))]


def crystal(k, ff, water, ions, comb):
    """The species of an ice or a salt crystal, the box, its density (g/cm3), and
    what is particular to it: note, start (lines of a .gro), solvate and gap (nm)."""
    cells = k['CELLS'].split()
    if len(cells) != 3 or not all(re.fullmatch(r'\d{1,3}', c) and int(c) for c in cells):
        raise BoxError('The size of the crystal must be three whole numbers of unit cells, for example 5 4 4.')
    cells = [int(c) for c in cells]
    number_of_cells = cells[0] * cells[1] * cells[2]
    shape = '%d × %d × %d cells' % tuple(cells)
    sol = water_kind(water, ff, comb)
    placed = number_of_cells * 8 * (sol['atoms'] if k['KIND1'] == 'ice' else 1)
    if placed > MAX_PLACED:
        raise BoxError('The crystal would hold %d atoms; %d is the most this source builds.' % (placed, MAX_PLACED))
    lines = []

    def put(name, molecule, atoms):
        for atom, x, y, z in atoms:
            lines.append('%5d%-5s%5s%5d%8.3f%8.3f%8.3f'
                         % (molecule % 100000, name, atom, (len(lines) + 1) % 100000, x, y, z))

    if k['KIND1'] == 'ice':
        box, waters, dipole = gmx_crystal.ice(cells, ICE_DENSITY, WATER_MASS)
        frame = water_atoms(water)
        for i, w in enumerate(waters):
            put('SOL', i + 1, gmx_crystal.place_water(*w, frame))
        note = 'ice Ih, ' + shape + ', disordered protons, ' + (
            'no net dipole' if dipole < 1e-6 else 'net dipole that of %.2g molecules' % dipole)
        if water != 'tip4pice':
            note += '. TIP4P/Ice is the water model made for ice (it melts near 270 K); others melt lower'
        species, solvate, gap = [dict(sol, n=len(waters))], False, 0
    else:
        gap = number(k['GAP'], 'The thickness of water', zero=True)
        a = SALT_CELL.get(tuple(ions))
        if a is None:
            raise BoxError('The lattice constant is known for NaCl and KCl only.')
        box, first, second = gmx_crystal.salt(cells, a, gap)
        for name, at in zip(ions, (first, second)):
            for x in at:
                put(name, len(lines) + 1, [(name, *x)])
        species, solvate = [dict(s, n=len(first)) for s in salt_kinds(ions, ff)], gap > 0
        note = 'crystal of ' + shape
        if solvate:
            free = box[0] * box[1] * box[2] - number_of_cells * a ** 3
            species.append(dict(sol, n=int(free * PER_NM3 / WATER_MASS)))
            note += ' in water, %g nm on every side' % gap
    box = [round(v, 5) for v in box]
    if sum(s['n'] * s['atoms'] for s in species) > MAX_ATOMS:
        raise BoxError('The box would hold more than %d atoms.' % MAX_ATOMS)
    start = ['Crystal', str(len(lines))] + lines + ['%10.5f%10.5f%10.5f' % tuple(box)]
    mass = sum(s['n'] * s['mass'] for s in species)
    return species, box, mass / PER_NM3 / (box[0] * box[1] * box[2]), dict(
        note=note, start=start, solvate=solvate, gap=gap)


def fits(box, vacuum):
    """Refuses a box that is too long with its vacuum."""
    longest = max(box[0], box[1], box[2] + vacuum)
    if longest > MAX_EDGE:
        raise BoxError('The box would be %.0f nm long%s; %d nm is the most a GROMACS file holds.%s' % (
            longest, ' with the vacuum' if vacuum else '', MAX_EDGE,
            ' A vacuum of twice the thickness of the slab is enough.' if vacuum else ''))


def topology(species, ff, own_rule):
    top = ['[ defaults ]', '1 2 no 1.0 1.0'] if own_rule else ['#include "%s.ff/forcefield.itp"' % ff]
    seen = set()
    for s in species:
        for section, lines in s['types']:
            fresh = [l for l in lines if section != 'atomtypes' or l.split()[0] not in seen]
            seen.update(l.split()[0] for l in lines if section == 'atomtypes')
            top += ['[ ' + section + ' ]'] + fresh
    for s in species:
        top += s['top']
    return top


def build(keys, ff='amber99sb-ildn', water='spce', pion='NA', nion='CL'):
    """The species, the edge (nm; three for a crystal), the density, the
    topology's lines, and a dict: vacuum (nm), and crystal()'s for a crystal."""
    k = dict(DEFAULT)
    k.update((key, value.strip()) for key, value in keys.items() if value.strip())
    vacuum = number(k['VACUUM'], 'The vacuum', zero=True)
    if vacuum > 500:
        raise BoxError('The vacuum is in nm, 500 at most.')
    if k['KIND1'] in ('ice', 'crystal'):
        species, box, rho, more = crystal(k, ff, water, (pion, nion), 1 if ff.startswith('gromos') else 2)
        fits(box, vacuum)
        return species, box, rho, topology(species, ff, False), dict(more, vacuum=vacuum)
    kinds = [k['KIND1']] + ([k['KIND2']] if k['KIND2'] != 'none' else [])
    # Alone, Lennard-Jones kinds have a [ defaults ] of their own (rule 2: σ and ε);
    # beside a force field they are written as that force field reads them.
    comb = 1 if ff.startswith('gromos') and any(kind != 'lj' for kind in kinds) else 2
    for kind in kinds:
        if kind not in ('lj', 'water', 'salt', 'mol'):
            raise BoxError(kind + ' is not a kind of molecule (lj, water, salt, mol; ice and crystal as the first).')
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
            new = [water_kind(water, ff, comb)]
        else:
            new = salt_kinds((pion, nion), ff)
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
    fits([edge] * 3, vacuum)
    return (species, edge, mass / PER_NM3 / edge ** 3, topology(species, ff, all(kind == 'lj' for kind in kinds)),
            dict(vacuum=vacuum))


def rotation(rng):
    """A uniformly distributed rotation (Shoemake), as ECCE-MD's fill draws it."""
    u, v, w = rng.random(), 2 * math.pi * rng.random(), 2 * math.pi * rng.random()
    x, y = math.sqrt(1 - u) * math.sin(v), math.sqrt(1 - u) * math.cos(v)
    z, e = math.sqrt(u) * math.sin(w), math.sqrt(u) * math.cos(w)
    return ((1 - 2 * (y * y + z * z), 2 * (x * y - z * e), 2 * (x * z + y * e)),
            (2 * (x * y + z * e), 1 - 2 * (x * x + z * z), 2 * (y * z - x * e)),
            (2 * (x * z - y * e), 2 * (y * z + x * e), 1 - 2 * (x * x + y * y)))


def pack(species, edge, seed=PACK_SEED):
    """The lines of a .gro, and how many of each kind it holds, with every
    molecule whole, at a random orientation,
    no atom closer to an atom of another molecule than the sum of their radii
    (lj: 0.4 σ, others CONTACT).  As ECCE-MD's fill, the molecules go first to
    the centres of the cells of a lattice in random order, a site where ten
    turns do not fit goes to the back of the queue, and then anywhere at all.
    A kind with a molecule that finds no room stops there: the box keeps fewer
    and Launch warns (the user decides)."""
    rng = random.Random(seed)
    total = sum(s['n'] for s in species)
    n = 1
    while n ** 3 < total:
        n += 1
    sites = [((i + 0.5) * edge / n, (j + 0.5) * edge / n, (k + 0.5) * edge / n)
             for i in range(n) for j in range(n) for k in range(n)]
    for i in range(len(sites) - 1, 0, -1):
        j = int(rng.random() * (i + 1))
        sites[i], sites[j] = sites[j], sites[i]
    reach = 2 * max(s['radius'] or CONTACT for s in species)
    cells = max(1, int(edge / reach))
    size = edge / cells
    grid = {}
    lines = []
    molecule = 0
    counts = []

    def cell(p):
        return tuple(int(c / size) % cells for c in p)

    def clear(atoms, r):
        for p in atoms:
            ci = cell(p)
            near = {((ci[0] + a) % cells, (ci[1] + b) % cells, (ci[2] + c) % cells)
                    for a in (-1, 0, 1) for b in (-1, 0, 1) for c in (-1, 0, 1)}
            for key in near:
                for q, rq in grid.get(key, ()):
                    d2 = 0.0
                    for k in range(3):
                        d = p[k] - q[k]
                        d -= edge * round(d / edge)
                        d2 += d * d
                    if d2 < (r + rq) ** 2:
                        return False
        return True

    for s in species:
        rows = s['gro'][2:2 + s['atoms']]
        names = [(l[5:10].strip(), l[10:15].strip()) for l in rows]
        xyz = [[float(l[20 + 8 * k:28 + 8 * k]) for k in range(3)] for l in rows]
        mid = [sum(p[k] for p in xyz) / len(xyz) for k in range(3)]
        offsets = [[p[k] - mid[k] for k in range(3)] for p in xyz]
        r = s['radius'] or CONTACT
        for placed in range(s['n']):
            for trial in range(PACK_TRIES):
                if trial % 10 == 0:
                    if trial and site is not None:
                        sites.append(site)
                    site = sites.pop(0) if sites and trial < PACK_TRIES // 2 else None
                centre = site or [rng.random() * edge for _ in range(3)]
                m = rotation(rng)
                atoms = [[centre[k] + sum(m[k][c] * o[c] for c in range(3)) for k in range(3)] for o in offsets]
                if clear(atoms, r):
                    break
            else:
                break
            site = None
            molecule += 1
            for (res, atom), p in zip(names, atoms):
                grid.setdefault(cell(p), []).append((p, r))
                lines.append('%5d%-5s%5s%5d%8.3f%8.3f%8.3f' % (molecule % 100000, res[:5], atom[:5],
                                                           (len(lines) + 1) % 100000, *p))
        else:
            placed = s['n']
        counts.append(placed)
    return ['Box of molecules', str(len(lines))] + lines + ['%10.5f%10.5f%10.5f' % (edge, edge, edge)], counts


def shortfall(species, counts, edge):
    """The warning for the kinds pack() could not place in full."""
    short = ['%d of the %d %s' % (c, s['n'], 'water' if s['name'] == 'SOL' else s['name'])
             for s, c in zip(species, counts) if c < s['n']]
    if not short:
        return ''
    return ('Only %s molecules fit in the cube of %.3f nm with their atoms apart; the box holds these. Choose a lower '
            'density, a longer edge or fewer molecules, or equilibrate at constant pressure.'
            % (' and '.join(short), edge))


def summary(species, edge, rho, more):
    box = edge if isinstance(edge, list) else [edge] * 3
    text = ', '.join('%s%d %s' % ('about ' if more.get('solvate') and s['name'] == 'SOL' else '', s['n'],
                                  'water' if s['name'] == 'SOL' else s['name']) for s in species)
    if box[0] == box[1] == box[2]:
        text += ' in a cube of %.3f nm' % box[0]
    else:
        text += ' in %.3f × %.3f × %.3f nm' % tuple(box)
    text += (' (%s)' % more['note'] if more.get('note') else '') + ': %.4g g/cm³.' % rho
    # the vacuum lengthens z
    edge = min(box if not more['vacuum'] else box[:2])
    if edge < 2.0:
        text += ' A cut-off must be below half the edge (%.2f nm): use more molecules, or a shorter cut-off.' % (edge / 2)
    charge = sum(s['n'] * s['charge'] for s in species)
    if abs(charge) > 0.01:
        text += ' The net charge is %+.3g e.' % charge
    if more['vacuum']:
        text += (' With %g nm of vacuum the box is %.3f nm along z. Run at constant volume: constant pressure closes the '
                 'vacuum.' % (more['vacuum'], box[2] + more['vacuum']))
        text += ' Turn the dispersion correction off; it assumes a uniform density.'
        if more['vacuum'] < 2 * box[2] - 0.05:
            text += (' PME repeats the slab along z, and a slab with a dipole acts on its images: a vacuum of twice its '
                     'thickness, %.1f nm, or more keeps that small.' % (2 * box[2]))
    return text


def recipe(species, edge, rho, top, more, seed=PACK_SEED):
    """The recipe lines gensub's job script reads back.  A box of molecules is
    packed here, as a crystal is built: the job starts from these coordinates."""
    warn = ''
    if 'start' not in more and sum(s['n'] * s['atoms'] for s in species) <= MAX_PLACED:
        start, counts = pack(species, edge, seed)
        warn = shortfall(species, counts, edge)
        # the summary, PLACED and the topology's [ molecules ] give what was packed
        species = [dict(s, n=c) for s, c in zip(species, counts) if c]
        rho = sum(s['n'] * s['mass'] for s in species) / PER_NM3 / edge ** 3
        more = dict(more, start=start, solvate=False, gap=0)
    lines = ['NOTE=' + summary(species, edge, rho, more) + (' WARNING: ' + warn if warn else ''),
             'VACUUM=%g' % more['vacuum']]
    if warn:
        # gromacs.launchpp shows it before the job is submitted
        lines.append('WARN=' + warn)
    if more['vacuum']:
        # the later runs' check (gmx_check) knows a slab by this
        thick = edge[2] if isinstance(edge, list) else edge
        top = ['; ECCE-SLAB thickness %.3f vacuum %g' % (thick, more['vacuum'])] + top
    lines += ['TOP=' + l for l in top]
    if 'start' in more:
        # the job begins from these coordinates, and adds water when it has to
        lines += ['PLACED=%s %d' % (s['name'], s['n']) for s in species if not (more['solvate'] and s['name'] == 'SOL')]
        return lines + ['SOLVATE=%d' % more['solvate'], 'GAP=%g' % more['gap']] + ['GRO=0 ' + l for l in more['start']]
    lines.append('EDGE=%.5f' % edge)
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
        species, edge, rho, _, more = build(keys, **{k: v for k, v in ions.items() if v})
    except BoxError as e:
        out.write((str(e) + '\n').encode('utf-8'))
        return 1
    out.write((summary(species, edge, rho, more) + '\n').encode('utf-8'))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1]))
