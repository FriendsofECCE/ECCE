#!/usr/bin/env python3
"""Mineral force fields for ai.lammps: ClayFF and MINFF as ECCE already has them.

scripts/minff_topology.py (atomipy) gives every atom its type and charge and
writes a GROMACS topology on the parameters shipped with ECCE.  Here that
topology is read, includes and #ifdef blocks and all, and turned into the
numbers LAMMPS needs.  Nothing is filled in: a type, bond or angle the force
field has no parameters for is an error naming it.
"""
import math
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

KJ_PER_KCAL = 4.184


class TopologyError(Exception):
    pass


def lines(path, defines):
    """The topology's active lines, comments off, includes read in place."""
    active = []
    text = Path(path).read_text(encoding='utf-8', errors='replace').replace('\\\n', ' ')
    for raw in text.splitlines():
        line = raw.split(';')[0].strip()
        word = line.split(None, 2) if line.startswith('#') else []
        if word and word[0] in ('#ifdef', '#ifndef'):
            active.append((word[1] in defines) == (word[0] == '#ifdef'))
        elif word and word[0] == '#else':
            active[-1] = not active[-1]
        elif word and word[0] == '#endif':
            active.pop()
        elif not line or not all(active):
            continue
        elif word and word[0] == '#define':
            defines[word[1]] = word[2] if len(word) > 2 else ''
        elif word and word[0] == '#include':
            for part in lines(Path(path).parent / word[1].strip('"<>'), defines):
                yield part
        elif not word:
            yield ' '.join(defines.get(w) or w for w in line.split())


class Topology:
    """[atoms], [bonds] and [angles] of the molecule MIN with their parameters."""

    def __init__(self, path):
        self.types, self.charges, self.molecules = {}, {}, {}
        self.bondtypes, self.angletypes = {}, {}
        section, molecule = '', None
        for line in lines(path, {}):
            if line.startswith('['):
                section = line.strip('[] ').lower()
                continue
            w = line.split()
            if section == 'atomtypes':
                # name, atomic number, mass, charge, A, sigma (nm), epsilon (kJ/mol)
                self.types[w[0]] = (float(w[-2]) * 10, float(w[-1]) / KJ_PER_KCAL)
                self.charges[w[0]] = float(w[3])
            elif section == 'bondtypes':
                self.bondtypes[frozenset(w[:2]), w[2]] = [float(x) for x in w[3:]]
            elif section == 'angletypes':
                self.angletypes[frozenset((w[0], w[2])), w[1], w[3]] = [float(x) for x in w[4:]]
            elif section == 'moleculetype':
                molecule = self.molecules.setdefault(w[0], dict(nrexcl=int(w[1]), atoms=[], bonds=[], angles=[]))
            elif section == 'atoms' and molecule is not None:
                molecule['atoms'].append((w[1], float(w[6]), float(w[7]) if len(w) > 7 else 0.0))
            elif section == 'bonds' and molecule is not None:
                molecule['bonds'].append((int(w[0]) - 1, int(w[1]) - 1, w[2], [float(x) for x in w[3:]]))
            elif section == 'angles' and molecule is not None:
                molecule['angles'].append((int(w[0]) - 1, int(w[1]) - 1, int(w[2]) - 1, w[3], [float(x) for x in w[4:]]))

    def bond(self, a, b, func, given):
        """(LAMMPS style, coefficients in kcal/mol and Angstrom)."""
        p = given or self.bondtypes.get((frozenset((a, b)), func))
        if not p:
            raise TopologyError('no parameters for the bond %s-%s' % (a, b))
        if func == '1':          # kb/2 (r - b0)^2 to K (r - r0)^2
            return 'harmonic', (p[1] / 2 / KJ_PER_KCAL / 100, p[0] * 10)
        if func == '3':          # D [1 - exp(-beta (r - b0))]^2
            return 'morse', (p[1] / KJ_PER_KCAL, p[2] / 10, p[0] * 10)
        raise TopologyError('the bond %s-%s has a form (GROMACS function %s) that is not converted' % (a, b, func))

    def angle(self, a, b, c, func, given):
        p = given or self.angletypes.get((frozenset((a, c)), b, func))
        if not p:
            raise TopologyError('no parameters for the angle %s-%s-%s' % (a, b, c))
        if func != '1':
            raise TopologyError('the angle %s-%s-%s has a form (GROMACS function %s) that is not converted' % (a, b, c, func))
        return p[1] / 2 / KJ_PER_KCAL, p[0]


def pdb(atoms, box):
    """The structure for atomipy: BOX's lengths and angles, atoms by element."""
    a, b, c = box.vectors
    n = [math.sqrt(sum(x * x for x in v)) for v in (a, b, c)]

    def angle(u, v, i, j):
        return math.degrees(math.acos(sum(x * y for x, y in zip(u, v)) / n[i] / n[j]))
    out = ['CRYST1%9.4f%9.4f%9.4f%7.3f%7.3f%7.3f P 1           1' % (
        n[0], n[1], n[2], angle(b, c, 1, 2), angle(a, c, 0, 2), angle(a, b, 0, 1))]
    for i, (s, r) in enumerate(atoms, 1):
        out.append('ATOM  %5d %4s %3s %s%4d    %8.3f%8.3f%8.3f%6.2f%6.2f          %2s' % (
            (i % 100000, s, 'MIN', 'A', 1) + tuple(r) + (1.0, 0.0, s)))
    return '\n'.join(out + ['END', ''])


def order(atoms, box, gro):
    """Check that atom i of conf.gro is atom i of the structure, up to a cell
    vector: the topology is written for that file."""
    rows = Path(gro).read_text().splitlines()
    if int(rows[1]) != len(atoms):
        raise TopologyError('the typed structure has %s atoms, not %d' % (rows[1].strip(), len(atoms)))
    for i, ((_, r), row) in enumerate(zip(atoms, rows[2:]), 1):
        d = [10 * float(row[20 + 8 * k:28 + 8 * k]) - r[k] for k in range(3)]
        for k in (2, 1, 0):
            turns = round(d[k] / box.lengths[k])
            d = [x - turns * y for x, y in zip(d, box.vectors[k])]
        if max(abs(x) for x in d) > 0.03:
            raise TopologyError('atom %d moved when the force field was assigned' % i)


def assign(atoms, box, forcefield, bend, angle_k):
    """Types, charges, bonds and angles of ATOMS [(symbol, [x, y, z])]."""
    home = os.environ.get('ECCE_HOME') or str(Path(__file__).resolve().parents[2])
    script = os.path.join(home, 'scripts', 'minff_topology.py')
    with tempfile.TemporaryDirectory(prefix='ecce-lammps-') as tmp:
        structure = os.path.join(tmp, 'structure.pdb')
        Path(structure).write_text(pdb(atoms, box))
        out = os.path.join(tmp, 'top')
        command = [sys.executable, script, 'build', structure, '-o', out, '--gui', '--forcefield', forcefield]
        command += ['--clayff-bend', bend] if forcefield == 'clayff' else ['--angle-k', angle_k]
        run = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
        if run.returncode:
            said = [l for l in run.stderr.splitlines() if l.strip()]
            raise TopologyError('the force field could not be assigned: ' + (said[-1] if said else 'no message'))
        order(atoms, box, os.path.join(out, 'conf.gro'))
        top = Topology(os.path.join(out, 'topol.top'))
    return Mineral(top, forcefield)


class Mineral:
    """The force field of one structure in kcal/mol, Angstrom, degrees."""

    def __init__(self, top, forcefield):
        molecule = top.molecules['MIN']
        self.atoms = list(molecule['atoms'])
        names = [a[0] for a in self.atoms]
        bonds, angles = list(molecule['bonds']), list(molecule['angles'])
        hydrogens = {i: [] for i, t in enumerate(names) if t == 'Ow'}
        if hydrogens and forcefield != 'clayff':
            raise TopologyError('water in MINFF needs a rigid water model, which the LAMMPS set-up does not write yet; '
                                'use ClayFF, or prepare the system for GROMACS')
        for i, j, _, _ in bonds:
            for o, h in ((i, j), (j, i)):
                if o in hydrogens:
                    hydrogens[o].append(h)
        for o, hs in hydrogens.items():
            if len(hs) != 2:
                raise TopologyError('the water molecule of atom %d has %d hydrogens' % (o + 1, len(hs)))
            for h in hs:
                # atomipy gives these the hydroxyl hydrogen's type and charge.
                names[h] = 'Hw'
                self.atoms[h] = ('Hw', top.charges['Hw'], self.atoms[h][2])
        # Any other oxygen with two hydrogens is a water atomipy did not see as
        # one: it would get a hydroxyl's charges.
        partners = {}
        for i, j, _, _ in bonds:
            for o, h in ((i, j), (j, i)):
                if names[o].startswith('O') and names[h] in ('H', 'Hw'):
                    partners.setdefault(o, []).append(h)
        for o, hs in partners.items():
            if len(hs) > 1 and o not in hydrogens:
                raise TopologyError('atom %d is an oxygen with %d hydrogens but was not recognised as water (type %s)' % (
                    o + 1, len(hs), names[o]))
        used = sorted(set(names))
        missing = [t for t in used if t not in top.types]
        if missing:
            raise TopologyError('the force field has no parameters for the atom types ' + ', '.join(missing) +
                                ' (type names are atomipy\'s; an element name means an unrecognised site)')
        # The paper's rounded oxygen charges leave about 0.01 e; more means that
        # an atom has the wrong type. A whole charge is a layer without its ions.
        total = sum(q for _, q, _ in self.atoms)
        if abs(total - round(total)) > 0.02:
            raise TopologyError('the assigned charges add up to %.3f e, which is no whole number: some atom has the '
                                'wrong type' % total)
        self.lj = {t: top.types[t] for t in used}
        if hydrogens:
            # Its own terms are in the molecule SOL, spc.itp; min.itp may list
            # the angle as well, which must then not count twice.
            water = top.molecules['SOL']
            bonds = [(i, j, water['bonds'][0][2], water['bonds'][0][3]) if i in hydrogens or j in hydrogens else (i, j, f, p)
                     for i, j, f, p in bonds]
            listed = {j for i, j, k, _, _ in angles if j in hydrogens and {i, k} == set(hydrogens[j])}
            angles += [(h[0], o, h[1]) + water['angles'][0][3:] for o, h in sorted(hydrogens.items()) if o not in listed]
        self.bonds = [(i, j) + top.bond(names[i], names[j], f, p) for i, j, f, p in bonds]
        self.angles = [(i, j, k, top.angle(names[i], names[j], names[k], f, p)) for i, j, k, f, p in angles]
        # Pairs left out of the nonbonded sum: MINFF 1-2; ClayFF 1-2 and, in
        # water, 1-3 (a hydroxyl has no 1-3 pair, metal-oxygen being no bond).
        self.special = '0 0 1' if hydrogens else '0 1 1'
        # Molecules: what the bonds join; the ions and metals stand alone.
        parent = list(range(len(names)))

        def root(i):
            while parent[i] != i:
                parent[i] = parent[parent[i]]
                i = parent[i]
            return i
        for i, j, _, _ in self.bonds:
            parent[max(root(i), root(j))] = min(root(i), root(j))
        number = {}
        self.molecule = [number.setdefault(root(i), len(number) + 1) for i in range(len(names))]
