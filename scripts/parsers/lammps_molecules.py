#!/usr/bin/env python3
"""Molecules with bonded force fields for LAMMPS (#1482).

    lammps_molecules.py processed.top conf.gro run.mdp folder

writes lammps.data and forcefield.lmpin, the lines a run needs before its own
(LAMMPS: include forcefield.lmpin), from the description in md_forcefield.py.
Units are real.  A term LAMMPS has no form for is refused by name.
"""
import math
import sys
from pathlib import Path

from lammps_data import Box
from md_forcefield import KJ_PER_KCAL, ForceFieldError, read_gromacs, read_mdp


# Stiffer than flexible water models, so that the minimum is close to the rigid shape (kcal/mol, Angstrom, radian).
WATER_BOND, WATER_ANGLE = 2000.0, 200.0


def num(*values):
    return ' '.join('%.10g' % v for v in values)


def same(a, b):
    return abs(a - b) <= 1e-5 * max(abs(a), abs(b))


def read_gro(path):
    """(positions in Angstrom, velocities in Angstrom/fs or None, cell)."""
    rows = Path(str(path)).read_text(encoding='utf-8', errors='replace').splitlines()
    n = int(rows[1])
    if len(rows) < n + 3:
        raise ForceFieldError('%s ends before its %d atoms and the box' % (path, n))
    x, v = [], []
    for row in rows[2:n + 2]:
        first = row.index('.', 20)
        width = row.index('.', first + 1) - first        # one more than the decimals say
        cut = [row[20 + k * width:20 + (k + 1) * width] for k in range(3)]
        x.append([10 * float(w) for w in cut])
        rest = row[20 + 3 * width:]
        if rest.strip():
            v.append([float(rest[k * width:(k + 1) * width]) / 100 for k in range(3)])
    b = [10 * float(w) for w in rows[n + 2].split()] + [0.0] * 6
    # GROMACS lists the diagonal first: v1x v2y v3z v1y v1z v2x v2z v3x v3y.
    return x, v if len(v) == n else None, [[b[0], b[3], b[4]], [b[5], b[1], b[6]], [b[7], b[8], b[2]]]


class Types:
    """Numbered coefficient lines of one kind, each written once."""

    def __init__(self):
        self.rows = {}

    def number(self, style, values, tag=''):
        return self.rows.setdefault((style, tuple(values), tag), len(self.rows) + 1)

    def styles(self):
        return sorted({style for style, _, _ in self.rows})

    def style(self):
        return ' '.join((['hybrid'] if len(self.styles()) > 1 else []) + self.styles())

    def lines(self):
        mixed = len(self.styles()) > 1
        return ['%d %s%s' % (n, style + ' ' if mixed else '', num(*values)) for (style, values, _), n in self.rows.items()]


class LammpsForceField:
    """FF in the terms of LAMMPS; before, after: the lines of the input on both
    sides of read_data; notes: where the two programs' settings differ."""

    def __init__(self, ff, settings, accuracy=1e-5):
        self.ff, self.settings, self.accuracy = ff, settings, accuracy
        self.notes = []
        self.kinds = {k: Types() for k in ('bond', 'angle', 'dihedral', 'improper')}
        self.shake_bonds, self.shake_angles = set(), set()
        self.used = [ff.molecules[name] for name, count in ff.system if count]
        # A LAMMPS atom type has one mass; repartitioned hydrogens differ in it.
        self.atomtypes = sorted({(a.type, a.mass) for m in self.used for a in m.atoms})
        self.charged = any(a.charge for m in self.used for a in m.atoms)
        for m in self.used:
            self.exclusions(m)
        self.lj14 = self.onefour()
        self.terms = {m.name: self.molecule(m) for m in self.used}
        self.before, self.after = self.styles()

    # -- nonbonded -------------------------------------------------------
    def exclusions(self, m):
        """special_bonds is one rule for the system: 1-2, 1-3 and 1-4 pairs out."""
        near = m.distances(3)
        for i, j in sorted(m.excluded() ^ set(near)):
            raise ForceFieldError('%s: the pair %d-%d is %s, which special_bonds cannot give' % (
                m.name, i + 1, j + 1, 'in the nonbonded sum although three bonds or fewer join it'
                if (i, j) in near else 'excluded although no three bonds join it'))
        for p in m.pairs:
            if near.get((min(p.atoms), max(p.atoms))) != 3:
                raise ForceFieldError('%s: the [ pairs ] entry %d-%d is no 1-4 pair' % (m.name, p.atoms[0] + 1, p.atoms[1] + 1))

    def onefour(self):
        """The factor of the 1-4 Lennard-Jones terms, or None if they have
        parameters of their own (CHARMM) or some 1-4 pairs have no term."""
        factors = []
        for m in self.used:
            pairs = [(min(p.atoms), max(p.atoms)) for p in m.pairs]
            if len(set(pairs)) != len(pairs):
                raise ForceFieldError('%s: a pair is listed twice in [ pairs ]' % m.name)
            if set(pairs) != {k for k, d in m.distances(3).items() if d == 3}:
                return None
            for p in m.pairs:
                sigma, epsilon = self.ff.lj(*(m.atoms[i].type for i in p.atoms))
                if not epsilon or not sigma:
                    if p.epsilon and p.sigma:
                        return None
                elif p.epsilon and not same(p.sigma, sigma):
                    return None
                else:
                    factors.append(p.epsilon / epsilon)
        if not factors:
            return 0.0
        return factors[0] if all(same(f, factors[0]) for f in factors) else None

    def paircoeffs(self):
        """(data lines, input lines).  With 1-4 parameters of their own the
        epsilon there is divided by the Coulomb factor: the weight of dihedral
        charmm multiplies both terms."""
        def coeff(a, b, row):
            sigma, epsilon = self.ff.lj(a, b)
            out = [epsilon / KJ_PER_KCAL, sigma * 10]
            if self.lj14 is None:
                sigma, epsilon = row.get(frozenset((a, b)), (sigma, epsilon))
                out += [epsilon / KJ_PER_KCAL / self.weight(), sigma * 10]
            return num(*out)
        own = {}
        for m in self.used if self.lj14 is None else ():
            for p in m.pairs:
                key = frozenset(m.atoms[i].type for i in p.atoms)
                have = own.setdefault(key, (p.sigma, p.epsilon))
                if not (same(have[0], p.sigma) and same(have[1], p.epsilon)):
                    raise ForceFieldError('%s: the 1-4 pairs of the types %s have different parameters' % (
                        m.name, '-'.join(sorted(key))))
        data = ['%d %s' % (i, coeff(a, a, own)) for i, (a, _) in enumerate(self.atomtypes, 1)]
        cross = ['pair_coeff %d %d %s' % (i, j, coeff(a, b, own))
                 for i, (a, _) in enumerate(self.atomtypes, 1) for j, (b, _) in enumerate(self.atomtypes, 1)
                 if i < j and (frozenset((a, b)) in own or frozenset((a, b)) in self.ff.overrides)]
        return data, cross

    def weight(self):
        if not 0 < self.ff.fudge_qq <= 1:
            raise ForceFieldError('1-4 terms with fudgeQQ %g cannot be written with dihedral charmm' % self.ff.fudge_qq)
        return self.ff.fudge_qq

    # -- bonded ----------------------------------------------------------
    def molecule(self, m):
        """{kind: [(type number, atoms)]} of one molecule."""
        out = {k: [] for k in self.kinds}

        def add(kind, atoms, style, values, tag=''):
            number = self.kinds[kind].number(style, values, tag)
            out[kind].append((number, atoms))
            return number
        partners = {}
        for t in m.bonds:
            r, k = t.values
            light = [i for i in t.atoms if m.atoms[i].name[:1].upper() == 'H']
            fixed = bool(light) and self.settings.constraints == 'h-bonds'
            n = add('bond', t.atoms, 'harmonic', (k / 2 / KJ_PER_KCAL / 100, r * 10), 'shake' if fixed else '')
            if fixed:
                self.shake_bonds.add(n)
                for i in t.atoms:
                    partners.setdefault(i, set()).update(set(t.atoms) - {i})
        for i, others in sorted(partners.items()):
            joined = {i} | others
            joined |= {k for j in others for k in partners[j]}
            if len(others) > 1 and len(joined) > len(others) + 1 or len(joined) > 4:
                raise ForceFieldError('%s: atom %d is in a group of %d atoms with constrained bonds; fix shake holds one '
                                      'atom and at most three on it (methane has four). Use no constraints for this system' % (m.name, i + 1, len(joined)))
        if m.water:
            o, h1, h2 = m.water.atoms
            # fix shake switches these terms off; they hold the water in a minimisation, which runs without it.
            for h in (h1, h2):
                self.shake_bonds.add(add('bond', (o, h), 'harmonic', (WATER_BOND, m.water.oh * 10), 'shake'))
            angle = 2 * math.degrees(math.asin(m.water.hh / 2 / m.water.oh))
            self.shake_angles.add(add('angle', (h1, o, h2), 'harmonic', (WATER_ANGLE, angle), 'shake'))
        for t in m.angles:
            v = t.values
            if t.form == 'urey-bradley':
                add('angle', t.atoms, 'charmm', (v[1] / 2 / KJ_PER_KCAL, v[0], v[3] / 2 / KJ_PER_KCAL / 100, v[2] * 10))
            else:
                add('angle', t.atoms, 'harmonic', (v[1] / 2 / KJ_PER_KCAL, v[0]))
        for t in m.dihedrals:
            self.dihedral(m, t, add)
        if self.lj14 is None:
            links = m.distances(1)
            near = {i: [k for pair in links if i in pair for k in pair if k != i] for i in range(len(m.atoms))}
            for p in m.pairs:
                i, l = p.atoms
                j, k = next((j, k) for j in near[i] for k in near[j] if k != i and l in near[k])
                add('dihedral', (i, j, k, l), 'charmm', (0.0, 1, 0, self.weight()), 'pair')
        return out

    def dihedral(self, m, t, add):
        v = t.values
        where = '%s: the %s dihedral %s' % (m.name, t.form, '-'.join(str(i + 1) for i in t.atoms))
        if t.form == 'periodic':
            if not same(v[0], round(v[0])) or v[2] < 0:
                raise ForceFieldError('%s has the phase %g and multiplicity %g; dihedral charmm takes whole degrees and '
                                      'no negative multiplicity' % (where, v[0], v[2]))
            add('dihedral', t.atoms, 'charmm', (v[1] / KJ_PER_KCAL, round(v[2]), round(v[0]), 0.0))
        elif t.form == 'periodic improper':
            if v[0] % 180 or not 0 <= v[2] <= 6:
                raise ForceFieldError('%s has the phase %g and multiplicity %g; improper cvff takes 0 or 180 degrees and '
                                      '0 to 6' % (where, v[0], v[2]))
            add('improper', t.atoms, 'cvff', (v[1] / KJ_PER_KCAL, 1 if v[0] % 360 == 0 else -1, round(v[2])))
        elif t.form == 'harmonic improper':
            if v[0]:
                # LAMMPS' angle has no sign: the mirror image would cost nothing.
                raise ForceFieldError('%s has its minimum at %g degrees; only planar ones are converted' % (where, v[0]))
            add('improper', t.atoms, 'harmonic', (v[1] / 2 / KJ_PER_KCAL, 0.0))
        elif t.form == 'ryckaert-bellemans':
            if v[5]:
                raise ForceFieldError(where + ' has a fifth power of the cosine (C5), dihedral multi/harmonic four')
            # psi = phi - 180: the odd powers change sign.
            add('dihedral', t.atoms, 'multi/harmonic', [c * (-1) ** n / KJ_PER_KCAL for n, c in enumerate(v[:5])])
        else:
            add('dihedral', t.atoms, 'opls', [f / KJ_PER_KCAL for f in v])

    # -- the input -------------------------------------------------------
    def styles(self):
        s = self.settings
        lj, coul = s.rvdw * 10, s.rcoulomb * 10
        own = self.lj14 is None
        if own and not (self.charged and s.coulomb == 'pme'):
            raise ForceFieldError('1-4 parameters of their own need charges and PME')
        inner = s.rswitch
        if own and inner is None:
            inner = s.rvdw - 0.1
            self.notes.append('pair lj/charmm switches the Lennard-Jones term off from %g to %g A; GROMACS cuts it' % (inner * 10, lj))
        elif inner is not None:
            self.notes.append('the switching function of LAMMPS (CHARMM) is not the polynomial of GROMACS')
        if inner is not None:
            if not (self.charged and s.coulomb == 'pme'):
                raise ForceFieldError('a switched Lennard-Jones term needs charges and PME here')
            pair = 'lj/charmm/coul/long ' + num(inner * 10, lj, coul)
        elif not self.charged:
            pair = 'lj/cut ' + num(lj)
        else:
            pair = 'lj/cut/coul/%s ' % ('long' if s.coulomb == 'pme' else 'cut') + num(lj, coul)
        before = ['units real', 'atom_style full', 'pair_style ' + pair]
        before += ['%s_style %s' % (k, t.style()) for k, t in self.kinds.items() if t.rows]
        lj14 = 0.0 if own else self.lj14
        qq14 = 0.0 if own or not any(m.pairs for m in self.used) else self.ff.fudge_qq
        before.append('special_bonds lj 0 0 %s coul 0 0 %s' % (num(lj14), num(qq14)))
        # The shift and the tail correction exclude each other in LAMMPS;
        # GROMACS' correction puts back what its shift took off.
        modify = ['mix', self.ff.combination]
        if inner is None:
            modify += ['shift', 'yes' if s.shift and not s.tail else 'no', 'tail', 'yes' if s.tail else 'no']
            if s.shift and not s.tail and lj14:
                self.notes.append('pair_modify shift also shifts the 1-4 terms: a constant energy, no force')
        elif s.tail:
            raise ForceFieldError('a dispersion correction with a switched Lennard-Jones term is not converted')
        before.append('pair_modify ' + ' '.join(modify))
        self.pairdata, after = self.paircoeffs()
        if self.charged and s.coulomb == 'pme':
            after.append('kspace_style pppm ' + num(self.accuracy))
        if self.shake_bonds:
            after.append('fix constraints all shake 1.0e-6 100 0 b ' + ' '.join(map(str, sorted(self.shake_bonds))) +
                         (' a ' + ' '.join(map(str, sorted(self.shake_angles))) if self.shake_angles else ''))
        return before, after

    def data(self, positions, cell, velocities=None):
        """The text of the data file."""
        box = Box(cell)
        numbers = {t: i for i, t in enumerate(self.atomtypes, 1)}
        atoms, moving, terms = [], [], {k: [] for k in self.kinds}
        total = sum(count * len(self.ff.molecules[name].atoms) for name, count in self.ff.system)
        if total != len(positions):
            raise ForceFieldError('the structure has %d atoms, the topology %d' % (len(positions), total))
        molecule = first = 0
        for name, count in self.ff.system:
            m = self.ff.molecules[name]
            for _ in range(count):
                molecule += 1
                for i, a in enumerate(m.atoms, first):
                    atoms.append('%d %d %d %s %s' % (i + 1, molecule, numbers[a.type, a.mass], num(a.charge),
                                                     ' '.join('%.6f' % x for x in box.place(positions[i]))))
                    if velocities:
                        moving.append('%d %s' % (i + 1, num(*box.place(velocities[i]))))
                for kind, rows in self.terms[name].items():
                    have = terms[kind]
                    have.extend('%d %d %s' % (len(have) + n, number, ' '.join(str(first + i + 1) for i in members))
                                for n, (number, members) in enumerate(rows, 1))
                first += len(m.atoms)
        out = ['LAMMPS data file from the shared force field description of ECCE', '', '%d atoms' % total]
        out += ['%d %ss' % (len(terms[k]), k) for k in terms if terms[k]]
        out += ['%d atom types' % len(self.atomtypes)]
        out += ['%d %s types' % (len(t.rows), k) for k, t in self.kinds.items() if t.rows]
        out += [''] + box.lines()

        def section(title, rows):
            if rows:
                out.extend(['', title, ''] + rows)
        section('Masses', ['%d %s # %s' % (i, num(mass), t) for i, (t, mass) in enumerate(self.atomtypes, 1)])
        section('Pair Coeffs', self.pairdata)
        for k, t in self.kinds.items():
            section(k.capitalize() + ' Coeffs', t.lines())
        section('Atoms # full', atoms)
        section('Velocities', moving)
        for k in terms:
            section(k.capitalize() + 's', terms[k])
        return '\n'.join(out) + '\n'

    def input(self, data='lammps.data'):
        """The lines before the run's own."""
        return '\n'.join(['# ' + n for n in self.notes] + self.before + ['read_data ' + data] + self.after) + '\n'


def main(argv):
    if len(argv) != 5:
        sys.exit(__doc__)
    top, gro, mdp, folder = argv[1:]
    try:
        field = LammpsForceField(read_gromacs(top), read_mdp(mdp))
        positions, velocities, cell = read_gro(gro)
        text = field.data(positions, cell, velocities)
    except (ForceFieldError, ValueError, OSError) as e:
        sys.exit('lammps_molecules.py: %s' % e)
    Path(folder).mkdir(parents=True, exist_ok=True)
    (Path(folder) / 'lammps.data').write_text(text)
    (Path(folder) / 'forcefield.lmpin').write_text(field.input())
    for note in field.notes:
        print('note: ' + note)


if __name__ == '__main__':
    main(sys.argv)
