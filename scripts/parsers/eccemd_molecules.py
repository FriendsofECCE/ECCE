"""What ECCE-MD has parameters for, and how a structure is read as those molecules.

The numbers repeat src/md/models.cpp where the generator needs them (density,
net charge, the shape of rigid molecules); tests/md/ecce_input_test.py compares.
"""
import math

NOBLE = ('Ne', 'Ar', 'Kr', 'Xe')
IONS = ('Na', 'Cl')
# Setting -> (model, model of the ions). No ions were fitted to flexible SPC.
WATERS = {'SPC/E (rigid)': ('spce', 'nacl-spce'), 'TIP3P (rigid)': ('tip3p', 'nacl-tip3p'),
          'SPC/Fw (flexible)': ('spcfw', None)}

# Atom type -> mass (u) and charge (e), by model.
TYPES = {
    'noble-gases': {'Ne': (20.1797, 0.0), 'Ar': (39.948, 0.0), 'Kr': (83.798, 0.0), 'Xe': (131.293, 0.0)},
    'spce': {'OW': (15.9994, -0.8476), 'HW': (1.008, 0.4238)},
    'tip3p': {'OW': (15.9994, -0.834), 'HW': (1.008, 0.417)},
    'spcfw': {'OW': (15.9994, -0.82), 'HW': (1.008, 0.41)},
    'nacl-spce': {'Na': (22.98977, 1.0), 'Cl': (35.453, -1.0)},
    'nacl-tip3p': {'Na': (22.98977, 1.0), 'Cl': (35.453, -1.0)},
    'trappe': {'CH4': (16.043, 0.0), 'CH3': (15.035, 0.0), 'CH2': (14.027, 0.0),
               'CM': (15.035, 0.265), 'OM': (15.9994, -0.7), 'HM': (1.008, 0.435)},
}

# Formula -> name in the input, and the types of its sites in the model's order.
KNOWN = {
    'H2O': ('water', ('OW', 'HW', 'HW')),
    'CH4': ('CH4', ('CH4',)),
    'C2H6': ('ethane', ('CH3', 'CH3')),
    'C3H8': ('propane', ('CH3', 'CH2', 'CH3')),
    'CH4O': ('methanol', ('CM', 'OM', 'HM')),
}
KNOWN.update({e: (e, (e,)) for e in NOBLE + IONS})

# Rigid distances in nm: (site, site, length). ecce-md corrects a molecule to
# them and stops when one is more than 10% off.
RIGID = {
    ('spce', 'water'): ((0, 1, 0.1), (0, 2, 0.1), (1, 2, 0.163298)),
    ('tip3p', 'water'): ((0, 1, 0.09572), (0, 2, 0.09572), (1, 2, 0.151390)),
    ('trappe', 'ethane'): ((0, 1, 0.154),),
    ('trappe', 'propane'): ((0, 1, 0.154), (1, 2, 0.154)),
    ('trappe', 'methanol'): ((0, 1, 0.143), (1, 2, 0.0945)),
}
# Molecules with hydrogens that are part of their carbon's site.
UNITED = ('CH4', 'ethane', 'propane', 'methanol')
OFFERED = 'Ne, Ar, Kr, Xe, Na+, Cl-, water, methane, ethane, propane and methanol'

# Covalent radii (Angstrom); a bond is at most 1.25 times their sum.
RADII = {'H': 0.31, 'C': 0.76, 'O': 0.66, 'Cl': 1.02}
ELEMENTS = set(RADII) | set(NOBLE) | set(IONS)


class MoleculeError(Exception):
    pass


def neighbours(atoms, edges):
    """Bonded atoms of each atom; EDGES of a rectangular box in Angstrom, or None."""
    reach = 1.25 * 2 * max(RADII.values())
    n = [max(1, int(e / reach)) for e in edges] if edges else None

    def cell(r):
        if n:
            return tuple(int(math.floor(r[k] / edges[k] * n[k])) % n[k] for k in range(3))
        return tuple(int(math.floor(x / reach)) for x in r)
    cells, bonded = {}, [[] for _ in atoms]
    for i, (symbol, r) in enumerate(atoms):
        if symbol not in RADII:
            continue
        home = cell(r)
        around = {tuple((home[k] + d[k]) % n[k] if n else home[k] + d[k] for k in range(3))
                  for d in ((x, y, z) for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1))}
        for where in around:
            for j in cells.get(where, ()):
                if distance(r, atoms[j][1], edges) < 1.25 * (RADII[symbol] + RADII[atoms[j][0]]):
                    bonded[i].append(j)
                    bonded[j].append(i)
        cells.setdefault(home, []).append(i)
    return bonded


def distance(a, b, edges):
    d = [x - y for x, y in zip(a, b)]
    if edges:
        d = [x - e * round(x / e) for x, e in zip(d, edges)]
    return math.sqrt(sum(x * x for x in d))


def nearest(r, origin, edges):
    """The image of R nearest to ORIGIN, relative to it."""
    d = [x - y for x, y in zip(r, origin)]
    return [x - e * round(x / e) for x, e in zip(d, edges)] if edges else d


def formula(symbols):
    order = sorted(set(symbols), key=lambda s: (s != 'C', s != 'H' or 'C' not in symbols, s))
    return ''.join(s + (str(symbols.count(s)) if symbols.count(s) > 1 else '') for s in order)


def sites(name, members, atoms, bonded):
    """The atoms that carry the sites of a molecule, in the model's order."""
    heavy = [i for i in members if atoms[i][0] != 'H']
    if name == 'water':
        return heavy + sorted(bonded[heavy[0]])
    if name == 'propane':
        middle = next(i for i in heavy if sum(atoms[j][0] == 'C' for j in bonded[i]) == 2)
        ends = [i for i in heavy if i != middle]
        return [ends[0], middle, ends[1]]
    if name == 'methanol':
        carbon, oxygen = sorted(heavy, key=lambda i: atoms[i][0])
        return [carbon, oxygen, next(i for i in bonded[oxygen] if atoms[i][0] == 'H')]
    return heavy


def recognise(atoms, edges=None):
    """[(name, types, [atom index of each site])], a molecule each, in the order
    of their first atoms. ATOMS are (element, [x, y, z] in Angstrom)."""
    strange = sorted({s for s, _ in atoms} - ELEMENTS)
    if strange:
        raise MoleculeError('there are no parameters for ' + ', '.join(strange) + '; ECCE-MD has them for ' + OFFERED)
    bonded = neighbours(atoms, edges)
    seen, found, unknown = [False] * len(atoms), [], {}
    for first in range(len(atoms)):
        if seen[first]:
            continue
        members, queue = [], [first]
        seen[first] = True
        while queue:
            i = queue.pop()
            members.append(i)
            for j in bonded[i]:
                if not seen[j]:
                    seen[j] = True
                    queue.append(j)
        members.sort()
        what = formula([atoms[i][0] for i in members])
        if what in KNOWN:
            name, types = KNOWN[what]
            found.append((name, types, sites(name, members, atoms, bonded)))
        else:
            unknown[what] = unknown.get(what, 0) + 1
    if unknown:
        raise MoleculeError('there are no parameters for ' + ', '.join(
            what + (' (%d of them)' % n if n > 1 else '') for what, n in unknown.items()) +
            '; ECCE-MD has them for ' + OFFERED)
    return found


def models(names, water):
    """The models a set of molecule names needs, for the water model WATER of WATERS."""
    chosen, ions = WATERS[water]
    out = ['noble-gases'] if any(n in NOBLE for n in names) else []
    if 'water' in names:
        out.append(chosen)
    if any(n in IONS for n in names):
        if ions is None:
            raise MoleculeError('there are no parameters for Na+ and Cl- with ' + water +
                                '; choose a rigid water model in Theory Details')
        out.append(ions)
    if any(n in ('CH4', 'ethane', 'propane', 'methanol') for n in names):
        out.append('trappe')
    return out
