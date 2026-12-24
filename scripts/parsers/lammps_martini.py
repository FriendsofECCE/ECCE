#!/usr/bin/env python3
"""A Martini 3 system prepared for GROMACS, in the terms of LAMMPS (#1207).

MartiniField is LammpsForceField (lammps_molecules.py) with what beads need:

- Lennard-Jones 12-6 of every pair of bead types as the force field lists it,
  zero at the cutoff;
- the reaction field of GROMACS with epsilon_rf infinite.  LAMMPS has none, but
      1/r + r^2/(2 c^3) - 3/(2 c)
          = [1/r - 2/c + r/c^2]     coul/dsf without damping
          + (c - r)^2 / (2 c^3)     harmonic/cut
  holds for every r, so the two styles together are that field, not a fit to it.
  LAMMPS gives an excluded pair the first line without its 1/r, as GROMACS
  does with the whole; a harmonic bond with its minimum at c adds the second.
- constraints that hold a group of beads rigid, and the massless sites on it,
  are one rigid body (fix rigid/small).  Other constraints are refused by name.
"""
import math
from itertools import combinations

import md_structure
from lammps_molecules import LammpsForceField, num
from md_forcefield import KJ_PER_KCAL, ForceFieldError

COULOMB = 332.06371          # LAMMPS' qqr2e in real units
SITE_MASS = 0.001            # LAMMPS takes no massless atom; a body of 400 does not notice
HOLD = 1000.0                # kcal/mol/Angstrom^2, what keeps a body's shape in a minimisation
STANDIN = 50000.0            # kJ/mol/nm^2: a bond as stiff as this stands for a constraint (-DFLEXIBLE)
POINTS = 1800


def image(d, cell):
    """The shortest copy of a vector in a cell given by its rows (a along x, b in xy)."""
    for k in (2, 1, 0):
        n = round(d[k] / cell[k][k])
        d = [x - n * c for x, c in zip(d, cell[k])]
    return d


class Body:
    """The rigid part of a molecule: beads at fixed distances, and the sites on them."""

    def __init__(self, m):
        frames = {i for s in m.sites for i in s.frame}
        bonds = {tuple(sorted(t.atoms)): t.values[0] for t in m.constraints}
        if not bonds:
            # Files made for a minimisation have stiff bonds in place of the constraints.
            bonds = {tuple(sorted(t.atoms)): t.values[0] for t in m.bonds
                     if t.form == 'harmonic' and t.values[1] >= STANDIN and set(t.atoms) <= frames}
        self.lengths = bonds
        self.beads = sorted({i for pair in bonds for i in pair})
        self.sites = m.sites
        missing = [p for p in combinations(self.beads, 2) if p not in bonds]
        if missing:
            raise ForceFieldError('%s has constraints that do not hold its beads as one rigid body (nothing fixes %s to %s); '
                                  'ECCE runs such a molecule with GROMACS only' % (
                                      m.name, m.atoms[missing[0][0]].name, m.atoms[missing[0][1]].name))
        for s in m.sites:
            if not set(s.frame) <= set(self.beads):
                raise ForceFieldError('%s has the virtual site %s on beads that are not held rigid; ECCE runs such a molecule '
                                      'with GROMACS only' % (m.name, m.atoms[s.atom].name))
        self.members = sorted(set(self.beads) | {s.atom for s in m.sites})

    def shape(self, m, x, cell):
        """Puts the lengths and the sites right, which the three decimals of a .gro
        file do not hold; x: the molecule's positions in Angstrom, changed here."""
        first = {p: image([a - b for a, b in zip(x[p[0]], x[p[1]])], cell) for p in self.lengths}
        now = {i: list(x[i]) for i in self.beads}
        shift = {p: [d - a + b for d, a, b in zip(first[p], x[p[0]], x[p[1]])] for p in first}
        for _ in range(500):
            worst = 0.0
            for (i, j), length in self.lengths.items():
                d = [a - b + s for a, b, s in zip(now[i], now[j], shift[i, j])]
                off = sum(c * c for c in d) - (10 * length) ** 2
                worst = max(worst, abs(off))
                along = sum(a * b for a, b in zip(d, first[i, j]))
                mi, mj = m.atoms[i].mass, m.atoms[j].mass
                g = off / (2 * along * (1 / mi + 1 / mj))
                now[i] = [a - g / mi * f for a, f in zip(now[i], first[i, j])]
                now[j] = [a + g / mj * f for a, f in zip(now[j], first[i, j])]
            if worst < 1e-9:
                break
        else:
            raise ForceFieldError('the rigid part of a %s in the structure is far from its shape' % m.name)
        for i in self.beads:
            x[i] = now[i]
        for s in self.sites:
            i, j, k = s.frame
            a = image([p - q for p, q in zip(x[j], x[i])], cell)
            b = image([p - q for p, q in zip(x[k], x[i])], cell)
            v = [s.values[0] * p + s.values[1] * q for p, q in zip(a, b)]
            if s.form == 4:
                cross = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
                v = [p + s.values[2] / 10 * q for p, q in zip(v, cross)]
            x[s.atom] = [p + q for p, q in zip(x[i], v)]

    def distances(self, m):
        """{(i, j): Angstrom} between all members, from the lengths alone."""
        x = {}
        first, rest = self.beads[0], self.beads[1:]
        x[first] = [0.0, 0.0, 0.0]
        length = lambda i, j: 10 * self.lengths[min(i, j), max(i, j)]
        if rest:
            x[rest[0]] = [length(first, rest[0]), 0.0, 0.0]
        if len(rest) > 1:
            a, b, c = length(first, rest[0]), length(first, rest[1]), length(rest[0], rest[1])
            u = (a * a + b * b - c * c) / 2 / a
            x[rest[1]] = [u, math.sqrt(max(b * b - u * u, 0.0)), 0.0]
        if len(rest) > 2:
            # Only the lengths are needed where no site stands on them.
            if self.sites:
                raise ForceFieldError('%s has virtual sites on a rigid group of more than three beads; ECCE runs such a molecule '
                                      'with GROMACS only' % m.name)
            return {p: 10 * d for p, d in self.lengths.items()}
        big = [[1e6, 0, 0], [0, 1e6, 0], [0, 0, 1e6]]
        self.shape(m, x, big)
        return {(i, j): math.dist(x[i], x[j]) for i, j in combinations(self.members, 2)}


class MartiniField(LammpsForceField):
    def __init__(self, ff, settings):
        if settings.rcoulomb != settings.rvdw or settings.rswitch is not None or not settings.shift or settings.tail:
            raise ForceFieldError('Martini in LAMMPS needs one cutoff for both nonbonded terms, with the Lennard-Jones term '
                                  'shifted to zero there (vdw-modifier = Potential-shift, DispCorr = no)')
        self.bodies = {}
        for m in (ff.molecules[name] for name, count in ff.system if count):
            if m.water or m.pairs or m.cmaps:
                raise ForceFieldError('%s has terms of an atomistic force field beside a reaction field; only Martini systems '
                                      'are run with one' % m.name)
            if m.constraints or m.sites:
                self.bodies[m.name] = Body(m)
        self.holding = {}            # bond type -> its length: keeps a body's shape while there are no rigid bodies
        self.tables = {}             # text -> name of its section in lammps.tables
        super().__init__(ff, settings)
        if self.tables:
            self.files['lammps.tables'] = '# by ECCE from the topology, kcal/mol and degrees\n' + ''.join('\n%s\n%s' % (name, text) for text, name in self.tables.items())

    def atomtype(self, m, i):
        a, body = m.atoms[i], self.bodies.get(m.name)
        site = body and any(s.atom == i for s in body.sites)
        # The Coulomb styles have a coefficient per pair of types, fix rigid/small a group made of types.
        return a.type, SITE_MASS if site else a.mass, a.charge, bool(body and i in body.members)

    def exclusions(self, m):
        joined = {tuple(sorted(t.atoms)) for t in m.bonds}
        for i, j in sorted(joined - m.excluded()):
            raise ForceFieldError('%s: the bonded beads %d-%d are not excluded from the nonbonded sum, which is not converted' % (
                m.name, i + 1, j + 1))

    def onefour(self):
        return 1.0

    def molecule(self, m):
        body = self.bodies.get(m.name)
        out = {k: [] for k in list(self.kinds) + ['cmap']}

        def add(kind, atoms, style, values, tag=''):
            number = self.kinds[kind].number(style, values, tag)
            out[kind].append((number, atoms))
            return number
        inside = set(combinations(body.members, 2)) if body else set()
        joined = set()
        for t in m.bonds:
            pair = tuple(sorted(t.atoms))
            if pair in inside and pair in body.lengths:
                continue
            joined.add(pair)
            add('bond', t.atoms, 'harmonic', (t.values[1] / 2 / KJ_PER_KCAL / 100, t.values[0] * 10))
        cut = self.settings.rcoulomb * 10
        lengths = body.distances(m) if body else {}
        # A site is drawn joined to the bead that places most of it, as in a GROMACS run.
        shown = set(body.lengths) | {tuple(sorted((s.atom, max(zip((1 - s.values[0] - s.values[1],) + s.values[:2], s.frame))[1])))
                                     for s in body.sites} if body else set()
        for i, j in sorted(m.excluded() | inside):
            qq = m.atoms[i].charge * m.atoms[j].charge
            if (i, j) in inside:
                self.holding[add('bond', (i, j), 'harmonic', (0.0, lengths[i, j]), 'body, drawn' if (i, j) in shown else 'body')] = lengths[i, j]
            elif not qq and (i, j) not in joined:
                # LAMMPS excludes bonded pairs only.
                add('bond', (i, j), 'harmonic', (0.0, 5.0), 'exclusion')
            if qq:
                add('bond', (i, j), 'harmonic', (COULOMB / self.settings.epsilon_r * qq / 2 / cut ** 3, cut), 'reaction field')
        for t in m.angles:
            theta, k = t.values[0], t.values[1] / 2 / KJ_PER_KCAL
            if t.form == 'harmonic':
                add('angle', t.atoms, 'harmonic', (k, theta))
            elif t.form == 'cosine-squared':
                add('angle', t.atoms, 'cosine/squared', (k, theta))
            elif t.form == 'restricted bending':
                add('angle', t.atoms, 'table', (), self.restricted(k, theta))
            else:
                raise ForceFieldError('%s has the angle form "%s", which is not one of Martini; it is not converted' % (m.name, t.form))
        for t in m.dihedrals:
            if t.form == 'harmonic improper' and t.values[0]:
                add('dihedral', t.atoms, 'table', (), self.torsion(t.values[1] / 2 / KJ_PER_KCAL, t.values[0]))
            else:
                self.dihedral(m, t, add)
        return out

    # -- forms LAMMPS (Debian's) has as a table only -----------------------
    def table(self, kind, head, rows):
        text = head + '\n\n' + ''.join('%d %s\n' % (n, row) for n, row in enumerate(rows, 1))
        return self.tables.setdefault(text, '%s_%d' % (kind, len(self.tables) + 1))

    def restricted(self, k, theta):
        """k (cos - cos0)^2 / sin^2, level where the angle would be straight or closed."""
        zero, rows = math.cos(math.radians(theta)), []
        for n in range(POINTS + 1):
            t = min(max(math.pi * n / POINTS, 0.01), math.pi - 0.01)
            c, s = math.cos(t), math.sin(t)
            force = 2 * k * (c - zero) / s + 2 * k * (c - zero) ** 2 * c / s ** 3
            rows.append('%.10g %.10g %.10g' % (180.0 * n / POINTS, k * (c - zero) ** 2 / s ** 2, math.radians(force)))
        return self.table('angle', 'N %d' % len(rows), rows)

    def torsion(self, k, phi):
        """k (x - phi)^2 with the difference between -180 and 180 degrees."""
        rows = []
        for n in range(POINTS):
            x = -180.0 + 360.0 * n / POINTS
            off = math.radians((x - phi + 180.0) % 360.0 - 180.0)
            rows.append('%.10g %.10g' % (x, k * off * off))
        return self.table('torsion', 'N %d NOF DEGREES' % len(rows), rows)

    def coefficients(self, kind):
        """The coefficient lines; a table is named by its file and section."""
        mixed = len(self.kinds[kind].styles()) > 1
        return ['%s_coeff %d %s' % (kind, n, ('table ' if mixed else '') + 'lammps.tables ' + tag if style == 'table' else
                                    (style + ' ' if mixed else '') + num(*values))
                for (style, values, tag), n in self.kinds[kind].rows.items()]

    # -- the input ---------------------------------------------------------
    def styles(self):
        cut = self.settings.rvdw * 10
        types = list(enumerate(self.atomtypes, 1))
        self.pairdata, lj, field = [], [], []
        for i, a in types:
            for j, b in types[i - 1:]:
                sigma, epsilon = self.ff.lj(a[0], b[0])
                lj.append((i, j, num(epsilon / KJ_PER_KCAL, sigma * 10)))
                if a[2] and b[2]:
                    k = COULOMB / self.settings.epsilon_r * a[2] * b[2] / 2 / cut ** 3
                    field += ['pair_coeff %d %d coul/dsf' % (i, j), 'pair_coeff %d %d harmonic/cut %s' % (i, j, num(k, cut))]
        lj = ['pair_coeff %d %d %s%s' % (i, j, 'lj/cut ' if field else '', values) for i, j, values in lj]
        pair = 'hybrid/overlay lj/cut %s coul/dsf 0 %s harmonic/cut' % (num(cut), num(cut)) if field else 'lj/cut ' + num(cut)
        before = ['units real', 'atom_style full', 'pair_style ' + pair]
        for k, t in self.kinds.items():
            if t.rows:
                names = [s + ' spline %d' % POINTS if s == 'table' else s for s in t.styles()]
                before.append('%s_style %s' % (k, ' '.join(['hybrid'] * (len(names) > 1) + names)))
        # Bonded pairs out, the next ones in full, as nrexcl 1 in the topology.
        before.append('special_bonds lj 0 1 1 coul 0 1 1')
        after = ['pair_modify shift yes', 'dielectric ' + num(self.settings.epsilon_r)] + lj + field
        for k in self.kinds:
            after += self.coefficients(k)
        self.notes += ['Martini beads: Lennard-Jones and reaction field (coul/dsf without damping + harmonic/cut) to %s Angstrom, '
                       'as in its reference settings' % num(cut)]
        rigid = [i for i, t in types if t[3]]
        if rigid:
            after += ['group ecce_rigid type ' + ' '.join(map(str, rigid)), 'group ecce_flexible subtract all ecce_rigid']
            self.notes.append('rigid bodies: ' + ', '.join(self.bodies))
        return before, after

    def hold(self, on):
        """The lines that keep the bodies' shape by bonds, for a minimisation, or stop it."""
        style = 'harmonic '
        mixed = len(self.kinds['bond'].styles()) > 1
        return ['bond_coeff %d %s%s' % (n, style if mixed else '', num(HOLD if on else 0.0, r)) for n, r in self.holding.items()]

    def datacoefficients(self, types):
        return []

    def drawing(self):
        """Comments of the input from which lammps.launchpp and lammps_mdsystem.py know the beads."""
        out = ['# molecules: ' + ' '.join('%s %d' % item for item in self.ff.system)]
        for i, (kind, *_) in enumerate(self.atomtypes, 1):
            sigma = self.ff.lj(kind, kind)[0]
            out.append('# bead %d %g %g %s %s' % (i, round(sigma * 5, 3) or 1.7, self.ff.types[kind].mass, md_structure.beadColour(kind), kind))
        drawn = [n for (_, _, tag), n in self.kinds['bond'].rows.items() if tag in ('', 'body, drawn')]
        return out + ['# bonds drawn: ' + ' '.join(map(str, drawn))]

    def placed(self, positions, cell):
        first, positions = 0, [list(x) for x in positions]
        for name, count in self.ff.system:
            m, body = self.ff.molecules[name], self.bodies.get(name)
            for _ in range(count):
                if body:
                    mine = positions[first:first + len(m.atoms)]
                    body.shape(m, mine, cell)
                    positions[first:first + len(m.atoms)] = mine
                first += len(m.atoms)
        return positions
