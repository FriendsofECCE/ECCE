#!/usr/bin/env python3
"""A lipid bilayer in water with the Martini 3 force field, ready for GROMACS.

    martini_bilayer.py --lipids POPC:64 --out DIR
    martini_bilayer.py --lipids POPC:48,POPG:16 --salt 0.15 --out DIR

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
        section = ''
        for line in lines:
            head = re.match(r'\s*\[\s*(\w+)\s*\]', line)
            words = bare(line)
            if head:
                section = head.group(1)
            elif not words:
                continue
            elif section == 'atoms':
                self.beads.append((words[1], words[4], float(words[6]), float(words[7]) if len(words) > 7 else None))
            elif section in ('bonds', 'constraints'):
                self.bonds.append((int(words[0]) - 1, int(words[1]) - 1))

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


def lipid_shape(mol, middle):
    """[(x, z)] nm of a lipid of the upper leaflet: a head in one line, two
    linker beads side by side at height `middle`, a tail below each."""
    names = [b[1] for b in mol.beads]
    if 'GL1' not in names or 'GL2' not in names or 'PO4' not in names:
        raise BuildError('%s is not a phospholipid with two tails; this builder makes no other lipid yet' % mol.name)
    links = {i: set() for i in range(len(names))}
    for a, b in mol.bonds:
        links[a].add(b)
        links[b].add(a)
    left, right, phosphate = names.index('GL1'), names.index('GL2'), names.index('PO4')
    place = {left: (-0.2, middle), right: (0.2, middle)}

    def line(start, came, x, sign, first):
        here, step = start, first
        while True:
            place[here] = (x, middle + sign * RISE * step)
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


def tail_length(mol):
    return round(max(-z for _, z in lipid_shape(mol, 0.0)) / RISE)


def build(folder, lipids, water=15, salt=0.0, seed=1):
    """The system: {box, molecules: [(Molecule, [xyz])], counts, charge}.
    `lipids` is [(name, number in each leaflet)], `water` beads per lipid."""
    known = molecules(folder)
    lost = [n for n, _ in lipids if n not in known]
    if lost:
        raise BuildError('no parameters for %s; there are: %s' % (
            ', '.join(lost), ' '.join(sorted(n for n, m in known.items() if any(b[1] == 'GL1' for b in m.beads)))))
    per_leaflet = sum(n for _, n in lipids)
    # Below this the box is narrower than twice the cutoff with its buffer.
    if min(n for _, n in lipids) < 1 or per_leaflet < 16:
        raise BuildError('a leaflet needs at least 16 lipids')
    if water < 5:
        raise BuildError('fewer than 5 water beads per lipid do not cover the bilayer')
    if salt < 0:
        raise BuildError('a salt concentration cannot be negative')
    rng = random.Random(seed)
    columns = math.ceil(math.sqrt(per_leaflet))
    rows = math.ceil(per_leaflet / columns)
    edge = math.sqrt(per_leaflet * START_AREA)
    dx, dy = edge / columns, edge / rows
    if min(dx, dy) < 0.74:      # an incomplete grid: rather a looser start than beads in one place
        edge *= 0.74 / min(dx, dy)
        dx, dy = edge / columns, edge / rows
    middle = 0.25 + RISE * max(tail_length(known[n]) for n, _ in lipids)
    shapes = {n: lipid_shape(known[n], middle) for n, _ in lipids}
    top = max(z for s in shapes.values() for _, z in s)

    placed = {n: [] for n, _ in lipids}
    for side in (1, -1):
        cells = rng.sample([(i, j) for i in range(columns) for j in range(rows)], per_leaflet)
        for name, number in lipids:
            for _ in range(number):
                i, j = cells.pop()
                quarter = rng.randrange(4)
                c, s = [(1, 0), (0, 1), (-1, 0), (0, -1)][quarter]
                placed[name].append([((i + .5) * dx + c * x, (j + .5) * dy + s * x, side * z)
                                     for x, z in shapes[name]])

    beads = water * 2 * per_leaflet
    charge = sum(known[n].charge * number * 2 for n, number in lipids)
    pairs = round(salt * beads * WATERS_PER_BEAD / WATER_MOLAR)
    ions = {'NA': pairs + max(0, -charge), 'CL': pairs + max(0, charge)}
    across = int(edge / SITE)
    layers = math.ceil((beads + sum(ions.values())) / across ** 2)
    height = 2 * top + (layers + 1) * SITE
    sites = [((i + .5) * edge / across, (j + .5) * edge / across, top + (k + 1) * SITE)
             for i in range(across) for j in range(across) for k in range(layers)]
    if 2 * beads < len(sites) or beads < sum(ions.values()):
        raise BuildError('too little water for these ions')
    chosen = rng.sample(sites, beads + sum(ions.values()))
    parts = [(known[n], placed[n]) for n, _ in lipids]
    split = {'NA': chosen[:ions['NA']], 'CL': chosen[ions['NA']:ions['NA'] + ions['CL']],
             'W': sorted(chosen[ions['NA'] + ions['CL']:], key=lambda p: (p[2], p))}
    parts += [(known[n], [[p] for p in split[n]]) for n in ('W', 'NA', 'CL') if split[n]]
    # The bilayer in the middle of the box, everything inside it.
    box = (edge, edge, height)
    whole = [(mol, [[(x, y, (z + height / 2) % height) for x, y, z in one] for one in copies])
             for mol, copies in parts]
    return {'box': box, 'molecules': whole, 'counts': [(m.name, len(c)) for m, c in whole],
            'charge': sum(m.charge * len(c) for m, c in whole), 'lipids': [n for n, _ in lipids]}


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
    named = any(re.match(r'b_', ' '.join(bare(x)[2:3])) for mol, _ in system['molecules'] for x in mol.lines)
    files = {'martini_beads.itp': main}
    text = ['; Taken by ECCE from the Martini 3 molecule files (Apache License 2.0), blocks',
            '; unchanged.  Cite for the lipids K. B. Pedersen et al., ACS Cent. Sci. 2025,',
            '; doi:10.1021/acscentsci.5c00755', '']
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


def minimise_mdp():
    return '; Martini 3 bilayer: minimisation\nintegrator               = steep\nnsteps                   = 3000\n' \
           'emtol                    = 100\nemstep                   = 0.01\nnstlog                   = 100\n' + FORCES


def dynamics_mdp(title, step, steps, temperature, seed, frames, start):
    every = max(20, steps // frames // 20 * 20)
    energy = min(every, 1000)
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
pcoupl                   = c-rescale
pcoupltype               = semiisotropic
nstpcouple               = 20
tau_p                    = 4.0
ref_p                    = 1.0 1.0
compressibility          = 3e-4 3e-4
comm-mode                = Linear
nstcomm                  = 100
comm-grps                = Membrane Solvent
""" % (temperature, temperature) + (
        'gen_vel                  = yes\ngen_temp                 = %g\ngen_seed                 = %d\n' % (temperature, seed)
        if start else 'gen_vel                  = no\ncontinuation             = yes\n')


def steps(temperature, nanoseconds, seed):
    """[(name, .mdp)]; short time steps first, as the grid of the start is no equilibrium."""
    return [('minimise', minimise_mdp()),
            ('settle', dynamics_mdp('first equilibration, 2 fs', 0.002, 10000, temperature, seed, 10, True)),
            ('equilibrate', dynamics_mdp('equilibration, 10 fs', 0.01, 100000, temperature, seed, 10, False)),
            ('production', dynamics_mdp('production, 20 fs', 0.02, max(20, round(nanoseconds * 50000)),
                                        temperature, seed, 1000, False))]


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


def write(out, folder, lipids, water, salt, temperature, nanoseconds, seed):
    system = build(folder, lipids, water, salt, seed)
    files, sigma, mass = topology(system, folder)
    files['conf.gro'] = gro(system, 'Martini 3 bilayer of ' + ' '.join(system['lipids']))
    files['index.ndx'] = index(system)
    files['beads.json'] = json.dumps(bead_styles(system, sigma, mass), indent=1) + '\n'
    plan = steps(temperature, nanoseconds, seed)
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
    ap.add_argument('--lipids', type=lipid_list, required=True, help='NAME:NUMBER in each leaflet, comma between lipids')
    ap.add_argument('--water', type=int, default=15, help='water beads per lipid, 4 molecules each (15)')
    ap.add_argument('--salt', type=float, default=0.0, help='NaCl in mol/l, besides the ions that neutralise (0)')
    ap.add_argument('--temperature', type=float, default=303.15, help='K (303.15)')
    ap.add_argument('--ns', type=float, default=100.0, help='length of the production run (100)')
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--forcefield', default=str(FORCEFIELD), help='folder with the Martini 3 .itp files')
    ap.add_argument('--out', required=True, help='folder for the files')
    a = ap.parse_args()
    try:
        system = write(a.out, a.forcefield, a.lipids, a.water, a.salt, a.temperature, a.ns, a.seed)
    except BuildError as exc:
        print('martini_bilayer: %s' % exc, file=sys.stderr)
        return 1
    print(' '.join('%s %d' % c for c in system['counts']), '| box %.2f %.2f %.2f nm' % system['box'],
          '| charge %d' % system['charge'])
    return 0


if __name__ == '__main__':
    sys.exit(main())
