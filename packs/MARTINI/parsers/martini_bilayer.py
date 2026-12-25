#!/usr/bin/env python3
"""A lipid bilayer in water with the Martini 3 force field, ready for GROMACS.

    martini_bilayer.py --lipids POPC:64 --out DIR
    martini_bilayer.py --lipids POPC:48,POPG:16 --salt 0.15 --out DIR
    martini_bilayer.py --upper POPC:45,CHOL:19 --lower POPE:64 --out DIR
    martini_bilayer.py --random --lipids POPC:64 --water 8 --out DIR

Writes conf.gro, topol.top, index.ndx, beads.json (what the Viewer needs of
each bead type), the .mdp files of the steps and run.sh.  Python only.
"""
import argparse
import json
import lzma
import math
import random
import re
import sys
from collections import Counter
from pathlib import Path

FORCEFIELD = Path(__file__).resolve().parent.parent / 'forcefield'
MAIN = 'martini_v3.0.0.itp'
BONDED = 'martini_v3.0.0_ffbonded_v2.itp'
WATERS_PER_BEAD = 4
WATER_MOLAR = 55.5
START_AREA = 0.66       # nm^2 per lipid: a little loose, the barostat closes it
STEROL_AREA = 0.40      # the same for a sterol
# Main transition in experiment, K; below it the lipid is a gel, not the fluid the class expects.
MELTS = {'DPPC': 314, 'DSPC': 328, 'DPPG': 314, 'DPPE': 336, 'POPE': 298, 'DMPC': 297}
RISE = 0.40             # nm between beads along the bilayer normal
SITE = 0.50             # nm between water sites; W has sigma 0.47
CHARGED = {1: 'NA', -1: 'CL'}
# By what the bead is, as the first letters of its type: head, linker, tail, water.
COLOURS = [('W', '#7fb2e5'), ('TQ', '#8a4fc7'), ('SQ', '#8a4fc7'), ('Q1', '#3050f8'), ('Q', '#ff8000'),
           ('P', '#2f9e77'), ('N', '#e04040'), ('C1', '#b0b0a0'), ('C', '#8c8c4a'), ('X', '#40a040')]


class BuildError(Exception):
    pass


def read(folder, name):
    path = Path(folder) / name
    if path.is_file():
        return path.read_text(encoding='utf-8', errors='replace')
    packed = Path(str(path) + '.xz')
    if packed.is_file():
        return lzma.decompress(packed.read_bytes()).decode('utf-8', errors='replace')
    raise BuildError('%s is not in the force field folder %s' % (name, folder))


def bare(line):
    return line.split(';', 1)[0].split()


class Molecule:
    """One [ moleculetype ]: its text and its beads (type, name, charge, mass or None)."""

    def __init__(self, name, lines):
        self.name, self.lines = name, lines
        self.beads, self.bonds = [], []
        self.rigid, self.sites = {}, {}
        section = ''
        for line in lines:
            head = re.match(r'\s*\[\s*(\w+)\s*\]', line)
            words = bare(line)
            if head:
                section = head.group(1)
            elif not words or words[0].startswith('#'):
                continue
            elif section == 'atoms':
                self.beads.append((words[1], words[4], float(words[6]), float(words[7]) if len(words) > 7 else None))
            elif section in ('bonds', 'constraints'):
                pair = (int(words[0]) - 1, int(words[1]) - 1)
                # Flexible and rigid forms of one bond stand side by side behind an #ifdef.
                if pair not in self.bonds and pair[::-1] not in self.bonds:
                    self.bonds.append(pair)
                if section == 'constraints':
                    self.rigid[frozenset(pair)] = float(words[3])
            elif section == 'virtual_sites3' and words[4] == '4':
                site, *frame = (int(x) - 1 for x in words[:4])
                a, b, c = (float(x) for x in words[5:8])
                self.sites[site] = (frame, a, b, c)
                # Drawn joined to the bead that places most of it, as in gmx_beads.py.
                self.bonds.append((site, max(zip((1 - a - b, a, b), frame))[1]))

    @property
    def charge(self):
        return round(sum(b[2] for b in self.beads))


def molecules(folder):
    """{name: Molecule} of every molecule file in the folder; the lipids of
    version 2 replace those of version 1 when a folder has both."""
    found = {}
    names = sorted({p.name[:-3] if p.name.endswith('.xz') else p.name for p in Path(folder).glob('martini_v3*.itp*')},
                   key=lambda n: (n.endswith('_v2.itp'), n))
    for name in names:
        if name in (MAIN, BONDED):
            continue
        for block in re.split(r'(?m)^(?=\s*\[\s*moleculetype\s*\])', read(folder, name))[1:]:
            lines = block.splitlines()
            title = next((bare(x) for x in lines[1:] if bare(x)), None)
            if title:
                found[title[0]] = Molecule(title[0], lines)
    return found


def sterol_shape(mol, middle):
    """[(x, y, z)] nm of a sterol of the upper leaflet, ROH at height `middle`: the
    rigid triangle from its constraints, the virtual sites on it, the tail below."""
    names = [b[1] for b in mol.beads]
    low, right, left = names.index('C1'), names.index('R2'), names.index('R1')
    try:
        a, b, c = (mol.rigid[frozenset(p)] for p in ((low, right), (low, left), (left, right)))
    except KeyError:
        raise BuildError('%s: the ring has no constraints' % mol.name) from None
    along = (a * a + b * b - c * c) / (2 * b)
    place = {low: (0.0, 0.0, 0.0), left: (0.0, 0.0, b), right: (math.sqrt(a * a - along * along), 0.0, along)}
    for site, (frame, p, q, w) in mol.sites.items():
        o, u, v = (place[i] for i in frame)
        u, v = [[x - y for x, y in zip(k, o)] for k in (u, v)]
        normal = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        place[site] = tuple(o[k] + p * u[k] + q * v[k] + w * normal[k] for k in range(3))
    place[names.index('C2')] = (0.0, 0.0, -0.44)
    if len(place) != len(names):
        raise BuildError('%s: a bead this builder cannot place' % mol.name)
    x, y = (sum(p[k] for p in place.values()) / len(place) for k in (0, 1))
    top = place[names.index('ROH')][2]
    return [(place[i][0] - x, place[i][1] - y, place[i][2] - top + middle) for i in range(len(names))]


def is_sterol(mol):
    return {'ROH', 'R1', 'R2', 'C1', 'C2'} <= {b[1] for b in mol.beads}


def lipid_shape(mol, middle):
    """[(x, y, z)] nm of a lipid of the upper leaflet: a head in one line, two
    linker beads side by side at height `middle`, a tail below each."""
    if is_sterol(mol):
        return sterol_shape(mol, middle)
    names = [b[1] for b in mol.beads]
    if 'GL1' not in names or 'GL2' not in names or 'PO4' not in names:
        raise BuildError('%s is not a phospholipid with two tails or a sterol; this builder makes no other lipid yet' % mol.name)
    links = {i: set() for i in range(len(names))}
    for a, b in mol.bonds:
        links[a].add(b)
        links[b].add(a)
    left, right, phosphate = names.index('GL1'), names.index('GL2'), names.index('PO4')
    place = {left: (-0.2, 0.0, middle), right: (0.2, 0.0, middle)}

    def line(start, came, x, sign, first):
        here, step = start, first
        while True:
            place[here] = (x, 0.0, middle + sign * RISE * step)
            onward = [n for n in links[here] if n not in place]
            if not onward:
                return
            if len(onward) > 1:
                raise BuildError('%s branches at %s; this builder makes only heads and tails in one line'
                                 % (mol.name, names[here]))
            here, step = onward[0], step + 1
    line(phosphate, left, 0.0, 1, 1)
    for link, x in ((left, -0.2), (right, 0.2)):
        for n in sorted(links[link]):
            if n not in place:
                line(n, link, x, -1, 1)
    if len(place) != len(names):
        raise BuildError('%s: beads that no bond joins' % mol.name)
    return [place[i] for i in range(len(names))]


def depth(mol):
    """nm from the linkers (of a sterol: its head) to the end of the tails"""
    return max(-p[2] for p in lipid_shape(mol, 0.0))


def leaflet_area(known, lipids):
    return sum(n * (STEROL_AREA if is_sterol(known[name]) else START_AREA) for name, n in lipids)


def checked(folder, leaflets, water, salt):
    """The molecules of the force field, after a look at what is asked for."""
    known = molecules(folder)
    lost = sorted({n for lipids in leaflets for n, _ in lipids if n not in known})
    if lost:
        raise BuildError('no parameters for %s; there are: %s' % (', '.join(lost), ' '.join(sorted(
            n for n, m in known.items() if is_sterol(m) or any(b[1] == 'GL1' for b in m.beads)))))
    # Below this the box is narrower than twice the cutoff with its buffer.
    if any(min(n for _, n in lipids) < 1 or sum(n for _, n in lipids) < 16 for lipids in leaflets):
        raise BuildError('a leaflet needs at least 16 lipids')
    for name in {n for lipids in leaflets for n, _ in lipids}:
        lipid_shape(known[name], 0.0)
    if all(is_sterol(known[n]) for lipids in leaflets for n, _ in lipids):
        raise BuildError('a sterol alone makes no bilayer')
    if water < 5:
        raise BuildError('fewer than 5 water beads per lipid do not cover the bilayer')
    if salt < 0:
        raise BuildError('a salt concentration cannot be negative')
    return known


def ions_for(charge, beads, salt):
    pairs = round(salt * beads * WATERS_PER_BEAD / WATER_MOLAR)
    return {'NA': pairs + max(0, -charge), 'CL': pairs + max(0, charge)}


def joined(known, placed, chosen, ions, box, names):
    """The system from the lipids and the places for ions and water."""
    split = {'NA': chosen[:ions['NA']], 'CL': chosen[ions['NA']:ions['NA'] + ions['CL']],
             'W': sorted(chosen[ions['NA'] + ions['CL']:], key=lambda p: (p[2], p))}
    whole = [(known[n], placed[n]) for n in names]
    whole += [(known[n], [[p] for p in split[n]]) for n in ('W', 'NA', 'CL') if split[n]]
    return {'box': box, 'molecules': whole, 'counts': [(m.name, len(c)) for m, c in whole],
            'charge': sum(m.charge * len(c) for m, c in whole), 'lipids': list(names)}


def build(folder, lipids, water=15, salt=0.0, seed=1, lower=None):
    """The system: {box, molecules: [(Molecule, [xyz])], counts, charge}.
    `lipids` is [(name, number)] of the upper leaflet and, without `lower`,
    of the other one too; `water` beads per lipid."""
    leaflets = [lipids, lipids if lower is None else lower]
    known = checked(folder, leaflets, water, salt)
    names = list(dict.fromkeys(n for one in leaflets for n, _ in one))
    rng = random.Random(seed)
    grids, edge = [], 0.0
    for one in leaflets:
        number = sum(n for _, n in one)
        columns = math.ceil(math.sqrt(number))
        rows = math.ceil(number / columns)
        # An incomplete grid, or many sterols: rather a looser start than beads in one place.
        edge = max(edge, math.sqrt(leaflet_area(known, one)), 0.74 * columns)
        grids.append((number, columns, rows))
    middle = 0.25 + max(depth(known[n]) for n in names)
    shapes = {n: lipid_shape(known[n], middle) for n in names}
    top = max(p[2] for s in shapes.values() for p in s)

    placed = {n: [] for n in names}
    for side, one, (number, columns, rows) in zip((1, -1), leaflets, grids):
        dx, dy = edge / columns, edge / rows
        cells = rng.sample([(i, j) for i in range(columns) for j in range(rows)], number)
        for name, copies in one:
            for _ in range(copies):
                i, j = cells.pop()
                c, s = [(1, 0), (0, 1), (-1, 0), (0, -1)][rng.randrange(4)]
                # The lower leaflet is turned, not mirrored: a sterol has a hand.
                placed[name].append([((i + .5) * dx + c * x - s * y * side, (j + .5) * dy + s * x + c * y * side, side * z)
                                     for x, y, z in shapes[name]])

    beads = water * sum(g[0] for g in grids)
    ions = ions_for(sum(known[n].charge * number for one in leaflets for n, number in one), beads, salt)
    across = int(edge / SITE)
    layers = math.ceil((beads + sum(ions.values())) / across ** 2)
    height = 2 * top + (layers + 1) * SITE
    sites = [((i + .5) * edge / across, (j + .5) * edge / across, top + (k + 1) * SITE)
             for i in range(across) for j in range(across) for k in range(layers)]
    if 2 * beads < len(sites) or beads < sum(ions.values()):
        raise BuildError('too little water for these ions')
    chosen = rng.sample(sites, beads + sum(ions.values()))
    # The bilayer in the middle of the box, everything inside it.
    placed = {n: [[(x, y, (z + height / 2) % height) for x, y, z in one] for one in copies] for n, copies in placed.items()}
    chosen = [(x, y, (z + height / 2) % height) for x, y, z in chosen]
    return joined(known, placed, chosen, ions, (edge, edge, height), names)


def turned(shape, rng):
    """The shape about its centre, turned at random (a uniform quaternion)."""
    a, b, c, d = (rng.gauss(0, 1) for _ in range(4))
    size = math.sqrt(a * a + b * b + c * c + d * d)
    a, b, c, d = a / size, b / size, c / size, d / size
    m = ((1 - 2 * (c * c + d * d), 2 * (b * c - a * d), 2 * (b * d + a * c)),
         (2 * (b * c + a * d), 1 - 2 * (b * b + d * d), 2 * (c * d - a * b)),
         (2 * (b * d - a * c), 2 * (c * d + a * b), 1 - 2 * (b * b + c * c)))
    centre = [sum(p[k] for p in shape) / len(shape) for k in range(3)]
    return [tuple(sum(row[k] * (p[k] - centre[k]) for k in range(3)) for row in m) for p in shape]


def build_random(folder, lipids, water=8, salt=0.0, seed=1, lower=None):
    """The same number of lipids and water, all at random in a cube: the start
    of a self-assembly.  The cube is loose, as nothing can be put at random
    into a liquid of full density; the barostat closes it."""
    leaflets = [lipids, lipids if lower is None else lower]
    known = checked(folder, leaflets, water, salt)
    names = list(dict.fromkeys(n for one in leaflets for n, _ in one))
    counts = {n: sum(k for one in leaflets for m, k in one if m == n) for n in names}
    beads = water * sum(counts.values())
    ions = ions_for(sum(known[n].charge * k for n, k in counts.items()), beads, salt)
    if beads < sum(ions.values()):
        raise BuildError('too little water for these ions')
    solvent = beads + sum(ions.values())
    rng = random.Random(seed)
    edge = (0.19 * (sum(len(known[n].beads) * k for n, k in counts.items()) + solvent)) ** (1 / 3)
    for _ in range(20):
        cells = max(3, int(edge / 0.40))    # a cell is wider than NEAR
        width, taken = edge / cells, {}

        def free(points, near):
            for p in points:
                at = [int(x / width) for x in p]
                for i in range(at[0] - 1, at[0] + 2):
                    for j in range(at[1] - 1, at[1] + 2):
                        for k in range(at[2] - 1, at[2] + 2):
                            for q in taken.get((i % cells, j % cells, k % cells), ()):
                                if sum((x - y - edge * round((x - y) / edge)) ** 2 for x, y in zip(p, q)) < near * near:
                                    return False
            return True
        placed, tries = {n: [] for n in names}, 0
        for name in rng.sample([n for n in names for _ in range(counts[n])], sum(counts.values())):
            shape = lipid_shape(known[name], 0.0)
            while tries < 200000:
                tries += 1
                at = [rng.random() * edge for _ in range(3)]
                one = [tuple(x + y for x, y in zip(p, at)) for p in turned(shape, rng)]
                inside = [tuple(x % edge % edge for x in p) for p in one]
                if free(inside, 0.38):
                    placed[name].append(one)
                    for p in inside:
                        taken.setdefault(tuple(int(x / width) % cells for x in p), []).append(p)
                    break
        across = int(edge / 0.48)
        sites = [tuple((i + .5) * edge / across for i in ijk) for ijk in
                 ((i, j, k) for i in range(across) for j in range(across) for k in range(across))]
        sites = [p for p in sites if free([p], 0.38)]
        if tries < 200000 and len(sites) >= solvent:
            return joined(known, placed, rng.sample(sites, solvent), ions, (edge, edge, edge), names)
        edge *= 1.03
    raise BuildError('the molecules could not be put into the box')


def notes(folder, system, leaflets, temperature):
    """What the user should know and nothing refuses."""
    known, out = molecules(folder), []
    for name in system['lipids']:
        if temperature < MELTS.get(name, 0):
            out.append('%s melts at about %d K in experiment; below it a fluid bilayer is not its stable state'
                       % (name, MELTS[name]))
    upper, lower = (leaflet_area(known, one) for one in leaflets)
    if abs(upper - lower) > 0.05 * max(upper, lower):
        out.append('the leaflets need about %.0f and %.0f nm^2: the wider one will be under pressure and the bilayer '
                   'may bend; change the numbers' % (upper, lower))
    return out


def gro(system, title):
    lines, atom, residue = [], 0, 0
    for mol, copies in system['molecules']:
        for one in copies:
            residue += 1
            for bead, xyz in zip(mol.beads, one):
                atom += 1
                lines.append('%5d%-5s%5s%5d%8.3f%8.3f%8.3f' % (
                    (residue % 100000, mol.name[:5], bead[1][:5], atom % 100000) + tuple(xyz)))
    return '\n'.join([title, '%d' % atom] + lines + ['%10.5f%10.5f%10.5f' % system['box']]) + '\n'


def used_types(system):
    return list(dict.fromkeys(b[0] for mol, _ in system['molecules'] for b in mol.beads))


def nonbonded(folder, types):
    """The [ defaults ], bead types and pairs of `types` from the 16 MB file."""
    want, out, atoms, pairs, section = set(types), [], {}, {}, ''
    for line in read(folder, MAIN).splitlines():
        if line.lstrip().startswith('['):
            section = line.strip(' []\t')
            continue
        words = bare(line)
        if not words:
            continue
        if section == 'defaults':
            defaults = line
        elif section == 'atomtypes' and words[0] in want:
            atoms[words[0]] = line
        elif section == 'nonbond_params' and words[0] in want and words[1] in want:
            pairs[frozenset(words[:2])] = line
    missing = want - set(atoms)
    gaps = [(a, b) for a in types for b in types if frozenset((a, b)) not in pairs]
    if missing or gaps:
        raise BuildError('the force field has no bead type or pair for %s' % (sorted(missing) or gaps[:3]))
    out = ['; Taken by ECCE from %s (Martini 3.0.0, Apache License 2.0): only the bead' % MAIN,
           '; types of this system, their lines unchanged.  Cite P. C. T. Souza et al.,',
           '; Nat. Methods 2021, 18, 382, doi:10.1038/s41592-021-01098-3', '',
           '[ defaults ]', defaults, '', '[ atomtypes ]'] + [atoms[t] for t in types]
    out += ['', '[ nonbond_params ]'] + list(pairs.values())
    sigma = {t: float(bare(pairs[frozenset((t,))])[3]) for t in types}
    mass = {t: float(bare(atoms[t])[1]) for t in types}
    return '\n'.join(out) + '\n', sigma, mass


def topology(system, folder):
    """{file name: text} of topol.top and the files it includes, and the bead types."""
    types = used_types(system)
    main, sigma, mass = nonbonded(folder, types)
    sterol = any(is_sterol(mol) for mol, _ in system['molecules'])
    named = any(re.match(r'b_', ' '.join(bare(x)[2:3])) for mol, _ in system['molecules'] for x in mol.lines)
    files = {'martini_beads.itp': main}
    text = ['; Taken by ECCE from the Martini 3 molecule files (Apache License 2.0), blocks',
            '; unchanged.  Cite for the lipids K. B. Pedersen et al., ACS Cent. Sci. 2025,',
            '; doi:10.1021/acscentsci.5c00755', '']
    if sterol:
        text[-1:] = ['; and for the sterol L. Borges-Araujo et al., doi:10.26434/chemrxiv-2023-lh7bq', '']
    for mol, _ in system['molecules']:
        text += [x.rstrip() for x in mol.lines if x.strip() and not x.lstrip().startswith(';')] + ['']
    files['martini_molecules.itp'] = '\n'.join(text)
    include = ['martini_beads.itp'] + ([BONDED] if named else []) + ['martini_molecules.itp']
    if named:
        files[BONDED] = read(folder, BONDED)
    files['topol.top'] = '\n'.join(
        ['#include "%s"' % n for n in include] +
        ['', '[ system ]', 'Martini 3 bilayer of ' + ' '.join(system['lipids']), '', '[ molecules ]'] +
        ['%-6s %6d' % c for c in system['counts']]) + '\n'
    return files, sigma, mass


def bead_styles(system, sigma, mass):
    """What ECCE's bead data holds of each type, and the type of every bead.
    The radius is half of the sigma of two equal beads, in Angstrom."""
    colour = {t: next((c for start, c in COLOURS if t.lstrip('ST').startswith(start) or t.startswith(start)), '#c0c0c0')
              for t in sigma}
    return {'types': [{'name': t, 'radius': round(sigma[t] * 5, 3), 'color': colour[t], 'mass': mass[t]}
                      for t in sigma],
            'molecules': [{'name': mol.name, 'count': len(copies), 'beads': [b[0] for b in mol.beads],
                           'names': [b[1] for b in mol.beads], 'bonds': mol.bonds}
                          for mol, copies in system['molecules']]}


def index(system):
    groups, atom = {'System': [], 'Membrane': [], 'Solvent': []}, 0
    for mol, copies in system['molecules']:
        size = len(mol.beads) * len(copies)
        numbers = range(atom + 1, atom + size + 1)
        groups['System'] += numbers
        groups['Membrane' if mol.name in system['lipids'] else 'Solvent'] += numbers
        atom += size
    return ''.join('[ %s ]\n%s\n' % (n, '\n'.join(' '.join(map(str, a[i:i + 15])) for i in range(0, len(a), 15)))
                   for n, a in groups.items())


# The settings the authors of the force field recommend (martini_v3.0_prod.mdp of
# 2024-12-20, https://cgmartini.nl/docs/downloads/example-input-files/md-parameters.html).
# The fixed neighbour list of 1.35 nm is deliberate: with GROMACS' own buffer the
# pressure of a membrane oscillates.
FORCES = """cutoff-scheme            = Verlet
nstlist                  = 20
rlist                    = 1.35
verlet-buffer-tolerance  = -1
pbc                      = xyz
coulombtype              = reaction-field
rcoulomb                 = 1.1
epsilon_r                = 15
epsilon_rf               = 0
vdwtype                  = cutoff
vdw-modifier             = Potential-shift-verlet
rvdw                     = 1.1
constraints              = none
"""


# Martini 3 cholesterol is a rigid triangle: with the default LINCS settings it
# takes up heat at 20 fs.
RIGID = 'lincs-order              = 8\nlincs-iter               = 2\n'


def minimise_mdp(sterol=False):
    return '; Martini 3 bilayer: minimisation\nintegrator               = steep\nnsteps                   = 3000\n' \
           'emtol                    = 100\nemstep                   = 0.01\nnstlog                   = 100\n' + FORCES + ('define                   = -DFLEXIBLE\n' if sterol else '')


def dynamics_mdp(title, step, steps, temperature, seed, frames, start, sterol=False, box='semiisotropic'):
    each = {'isotropic': '%s', 'semiisotropic': '%s %s', 'anisotropic': '%s %s %s 0 0 0'}[box]
    every = max(20, steps // frames // 20 * 20)
    energy = min(every, 1000)
    #  GROMACS has no anisotropic C-rescale and warns of Berendsen; Parrinello-Rahman
    #  wants a longer coupling time.
    barostat, tau_p = ('Parrinello-Rahman', 12.0) if box == 'anisotropic' else ('c-rescale', 4.0)
    return '; Martini 3 bilayer: %s\n' % title + """integrator               = md
dt                       = %g
nsteps                   = %d
nstxout-compressed       = %d
compressed-x-precision   = 100
nstlog                   = %d
nstenergy                = %d
nstcalcenergy            = 20
""" % (step, steps, every, every, energy) + FORCES + """tcoupl                   = v-rescale
nsttcouple               = 20
tc-grps                  = Membrane Solvent
tau_t                    = 1.0 1.0
ref_t                    = %g %g
pcoupl                   = %s
pcoupltype               = %s
nstpcouple               = 20
tau_p                    = %.1f
ref_p                    = %s
compressibility          = %s
comm-mode                = Linear
nstcomm                  = 100
comm-grps                = Membrane Solvent
""" % (temperature, temperature, barostat, box, tau_p, each.replace('%s', '1.0'), each.replace('%s', '3e-4')) + (RIGID if sterol else '') + (
        'gen_vel                  = yes\ngen_temp                 = %g\ngen_seed                 = %d\n' % (temperature, seed)
        if start else 'gen_vel                  = no\ncontinuation             = yes\n')


def steps(temperature, nanoseconds, seed, sterol=False, assembly=False):
    """[(name, .mdp)]; short time steps first, as the grid of the start is no equilibrium.
    A bilayer that assembles may lie along any side of the box: the cube stays a
    cube until it is there, then each side finds its own length."""
    box = 'isotropic' if assembly else 'semiisotropic'

    def run(title, step, number, frames, start=False, box=box):
        return dynamics_mdp(title, step, number, temperature, seed, frames, start, sterol, box)
    plan = [('minimise', minimise_mdp(sterol)),
            ('settle', run('first equilibration, 2 fs', 0.002, 10000, 10, True))]
    length = max(20, round(nanoseconds * 50000))
    if assembly:
        return plan + [('assemble', run('self-assembly, 20 fs', 0.02, length, 500)),
                       ('relax', run('the box takes the shape of the bilayer, 20 fs', 0.02, max(20, length // 4), 100,
                                     box='anisotropic'))]
    return plan + [('equilibrate', run('equilibration, 10 fs', 0.01, 100000, 10)),
                   ('production', run('production, 20 fs', 0.02, length, 1000))]


def run_script(names):
    out = ['#!/bin/sh', '# The steps in order.  GMX: the program; MDRUN: options for mdrun, such as "-nt 4".',
           'set -e', 'cd "$(dirname "$0")"', 'GMX=${GMX:-gmx}', 'from=conf.gro', 'state=']
    for name in names:
        out += ['if [ ! -f %s.gro ]; then' % name,
                '  "$GMX" grompp -f %s.mdp -c $from $state -p topol.top -n index.ndx -o %s.tpr -po %s.out.mdp' % (
                    (name,) * 3),
                '  "$GMX" mdrun $MDRUN -deffnm %s -cpi %s.cpt' % (name, name), 'fi',
                'from=%s.gro' % name] + (['state="-t %s.cpt"' % name] if name != 'minimise' else [])
    return '\n'.join(out) + '\n'


def write(out, folder, lipids, water, salt, temperature, nanoseconds, seed, lower=None, assembly=False):
    system = (build_random if assembly else build)(folder, lipids, water, salt, seed, lower)
    files, sigma, mass = topology(system, folder)
    files['conf.gro'] = gro(system, 'Martini 3 bilayer of ' + ' '.join(system['lipids']))
    files['index.ndx'] = index(system)
    files['beads.json'] = json.dumps(bead_styles(system, sigma, mass), indent=1) + '\n'
    plan = steps(temperature, nanoseconds, seed, any(is_sterol(m) for m, _ in system['molecules']), assembly)
    files.update((name + '.mdp', text) for name, text in plan)
    files['run.sh'] = run_script([name for name, _ in plan])
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    for name, text in files.items():
        (out / name).write_text(text, encoding='utf-8', newline='\n')
    return system


def lipid_list(text):
    out = []
    for part in text.split(','):
        name, colon, number = part.strip().partition(':')
        if not name or not number.isdigit():
            raise argparse.ArgumentTypeError('write lipids as NAME:NUMBER,... with the number in each leaflet')
        out.append((name, int(number)))
    if max(Counter(n for n, _ in out).values()) > 1:
        raise argparse.ArgumentTypeError('a lipid is named twice')
    return out


def main():
    ap = argparse.ArgumentParser(description='A Martini 3 lipid bilayer in water, as input for GROMACS.')
    ap.add_argument('--lipids', type=lipid_list, help='NAME:NUMBER in each leaflet, comma between lipids')
    ap.add_argument('--upper', type=lipid_list, help='the upper leaflet alone, with --lower instead of --lipids')
    ap.add_argument('--lower', type=lipid_list, help='the lower leaflet')
    ap.add_argument('--random', action='store_true', help='lipids and water at random in a cube, for self-assembly')
    ap.add_argument('--list', action='store_true', help='the lipids there are parameters for')
    ap.add_argument('--water', type=int, help='water beads per lipid, 4 molecules each (15; 8 with --random)')
    ap.add_argument('--salt', type=float, default=0.0, help='NaCl in mol/l, besides the ions that neutralise (0)')
    ap.add_argument('--temperature', type=float, default=303.15, help='K (303.15)')
    ap.add_argument('--ns', type=float, default=100.0, help='length of the production run (100)')
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--forcefield', default=str(FORCEFIELD), help='folder with the Martini 3 .itp files')
    ap.add_argument('--out', help='folder for the files')
    a = ap.parse_args()
    try:
        if a.list:
            print(' '.join(sorted(n for n, m in molecules(a.forcefield).items()
                                  if is_sterol(m) or any(b[1] == 'GL1' for b in m.beads))))
            return 0
        if not a.out or not (a.upper and a.lower and not a.lipids or a.lipids and not a.upper and not a.lower):
            ap.error('give --out and either --lipids or both of --upper and --lower')
        leaflets = [a.lipids or a.upper, a.lipids or a.lower]
        system = write(a.out, a.forcefield, leaflets[0], a.water or (8 if a.random else 15), a.salt, a.temperature,
                       a.ns, a.seed, leaflets[1], a.random)
        for note in notes(a.forcefield, system, leaflets, a.temperature):
            print('note: ' + note, file=sys.stderr)
    except BuildError as exc:
        print('martini_bilayer: %s' % exc, file=sys.stderr)
        return 1
    print(' '.join('%s %d' % c for c in system['counts']), '| box %.2f %.2f %.2f nm' % system['box'],
          '| charge %d' % system['charge'])
    return 0


if __name__ == '__main__':
    sys.exit(main())
