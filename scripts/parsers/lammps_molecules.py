#!/usr/bin/env python3
"""Molecules with bonded force fields for LAMMPS (#1482).

    lammps_molecules.py processed.top conf.gro run.mdp folder

writes lammps.data (and lammps.cmap, CHARMM's torsion maps, or a Martini molecule's tables) and forcefield.lmpin, the lines a run needs before its own
(LAMMPS: include forcefield.lmpin), from the description in md_forcefield.py.
Units are real.  A term LAMMPS has no form for is refused by name.
"""
import math
import sys
from copy import copy
from pathlib import Path

from lammps_data import Box
from md_forcefield import KJ_PER_KCAL, ForceFieldError, read_gromacs, read_mdp


# Stiffer than flexible water models, so that the minimum is close to the rigid shape (kcal/mol, Angstrom, radian).
WATER_BOND, WATER_ANGLE = 2000.0, 200.0
# Has a table of 1-4 parameters for dihedral charmm; with a cutoff below any distance nothing else.
HOLDER = 'lj/charmm/coul/charmm'
MAPS, GRID = 6, 24           # what the file of fix cmap holds, no more and no less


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


def merged(m):
    """M with the fourth site of its water put on the oxygen: the tip4p styles
    of LAMMPS take the charge from there and place it themselves."""
    if not (m.water and m.sites):
        return m
    out = copy(m)
    out.atoms = [m.atoms[0]._replace(charge=m.atoms[3].charge)] + m.atoms[1:3]
    out.exclusions = {pair for pair in m.excluded() if 3 not in pair}
    return out


class LammpsForceField:
    """FF in the terms of LAMMPS; before, after: the lines of the input on both
    sides of read_data; notes: where the two programs' settings differ."""

    def __init__(self, ff, settings, accuracy=1e-5):
        self.ff, self.settings, self.accuracy = ff, settings, accuracy
        self.notes, self.fixes = [], []
        self.kinds = {k: Types() for k in ('bond', 'angle', 'dihedral', 'improper')}
        self.shake_bonds, self.shake_angles = set(), set()
        self.molecules = {name: merged(m) for name, m in ff.molecules.items()}
        self.used = [self.molecules[name] for name, count in ff.system if count]
        self.files = {}              # name -> text of what the input reads besides the data
        self.maps = {}               # values of a torsion map -> its number
        self.loose = []              # groups whose bonds with hydrogen stay flexible
        self.site = None             # the types and the distance of four-site water
        # A LAMMPS atom type has one mass; repartitioned hydrogens differ in it.
        self.atomtypes = sorted({self.atomtype(m, i) for m in self.used for i in range(len(m.atoms))})
        self.charged = any(a.charge for m in self.used for a in m.atoms)
        for m in self.used:
            self.exclusions(m)
        self.lj14 = self.onefour()
        self.terms = {m.name: self.molecule(m) for m in self.used}
        if self.loose:
            self.notes.append('bonds with hydrogen left flexible, fix shake holds at most three on one atom (time step 1 fs): ' + '; '.join(self.loose))
        self.before, self.after = self.styles()
        self.reading = ''            # what read_data has to know besides the file
        if self.maps:
            self.reading = ' fix cmap crossterm CMAP'
            self.fixes = ['fix cmap all cmap lammps.cmap']
            self.files['lammps.cmap'] = self.cmap()

    def atomtype(self, m, i):
        """What makes a LAMMPS atom type: (type, mass) and what a derived class adds."""
        return m.atoms[i].type, m.atoms[i].mass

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
        """(data lines, input lines) of the only pair style, or no data lines
        and those of a hybrid."""
        def coeff(a, b):
            sigma, epsilon = self.ff.lj(a, b)
            return num(epsilon / KJ_PER_KCAL, sigma * 10)

        def coeff14(a, b):
            # The weight of dihedral charmm multiplies both terms.
            sigma, epsilon = own.get(frozenset((a, b))) or self.ff.lj(a, b)
            return '0 %s %s' % (num(sigma * 10), num(epsilon / KJ_PER_KCAL / self.weight(), sigma * 10))
        own = {}
        for m in self.used if self.lj14 is None else ():
            for p in m.pairs:
                key = frozenset(m.atoms[i].type for i in p.atoms)
                have = own.setdefault(key, (p.sigma, p.epsilon))
                if not (same(have[0], p.sigma) and same(have[1], p.epsilon)):
                    raise ForceFieldError('%s: the 1-4 pairs of the types %s have different parameters' % (
                        m.name, '-'.join(sorted(key))))
        types = [(i, t[:2]) for i, t in enumerate(self.atomtypes, 1)]
        if len(self.pairstyles) == 1:
            return ['%d %s' % (i, coeff(a, a)) for i, (a, _) in types], \
                ['pair_coeff %d %d %s' % (i, j, coeff(a, b)) for i, (a, _) in types for j, (b, _) in types
                 if i < j and frozenset((a, b)) in self.ff.overrides]
        rows = []
        for style in (p.split()[0] for p in self.pairstyles):
            if not style.startswith('lj/'):
                rows.append('pair_coeff * * ' + style)
                continue
            # Every pair: a hybrid mixes none of its styles where one has a line of its own.
            get = coeff14 if style == HOLDER else coeff
            rows += ['pair_coeff %d %d %s %s' % (i, j, style, get(a, b)) for i, (a, _) in types for j, (b, _) in types if i <= j]
        return [], rows

    def weight(self):
        if not 0 < self.ff.fudge_qq <= 1:
            raise ForceFieldError('1-4 terms with fudgeQQ %g cannot be written with dihedral charmm' % self.ff.fudge_qq)
        return self.ff.fudge_qq

    # -- bonded ----------------------------------------------------------
    def molecule(self, m):
        """{kind: [(type number, atoms)]} of one molecule."""
        out = {k: [] for k in list(self.kinds) + ['cmap']}

        def add(kind, atoms, style, values, tag=''):
            number = self.kinds[kind].number(style, values, tag)
            out[kind].append((number, atoms))
            return number
        held = self.held(m)
        for t in m.bonds:
            r, k = t.values
            fixed = t.atoms in held
            n = add('bond', t.atoms, 'harmonic', (k / 2 / KJ_PER_KCAL / 100, r * 10), 'shake' if fixed else '')
            if fixed:
                self.shake_bonds.add(n)
        if m.water:
            o, h1, h2 = m.water.atoms
            # fix shake switches these terms off; they hold the water in a minimisation, which runs without it.
            for h in (h1, h2):
                self.shake_bonds.add(add('bond', (o, h), 'harmonic', (WATER_BOND, m.water.oh * 10), 'shake'))
            angle = 2 * math.degrees(math.asin(m.water.hh / 2 / m.water.oh))
            bent = add('angle', (h1, o, h2), 'harmonic', (WATER_ANGLE, angle), 'shake')
            self.shake_angles.add(bent)
            if m.sites:
                names = [m.atoms[i].type for i in m.water.atoms]
                kinds = [next(n for n, t in enumerate(self.atomtypes, 1) if t[0] == name) for name in names[:2]]
                away = 2 * m.sites[0].values[0] * math.sqrt(m.water.oh ** 2 - m.water.hh ** 2 / 4) * 10
                site = kinds + [out['bond'][0][0], bent, away]
                others = {a.type for u in self.used if not (u.water and u.sites) for a in u.atoms}
                if names[1] != names[2] or set(names) & others or self.site not in (None, site):
                    raise ForceFieldError('%s: LAMMPS takes one model of four-site water, whose O and H have types of their own' % m.name)
                self.site = site
        for t in m.angles:
            v = t.values
            if t.form == 'urey-bradley':
                add('angle', t.atoms, 'charmm', (v[1] / 2 / KJ_PER_KCAL, v[0], v[3] / 2 / KJ_PER_KCAL / 100, v[2] * 10))
            elif t.form == 'harmonic':
                add('angle', t.atoms, 'harmonic', (v[1] / 2 / KJ_PER_KCAL, v[0]))
            else:
                raise ForceFieldError('%s, [ angles ] %s: function %d is not converted for atomistic molecules' % (
                    m.name, ' '.join(str(i + 1) for i in t.atoms), 2 if t.form == 'cosine-squared' else 10))
        for t in m.dihedrals:
            self.dihedral(m, t, add)
        for t in m.cmaps:
            number = self.maps.setdefault(t.values, len(self.maps) + 1)
            if len(t.values) != GRID ** 2 or number > MAPS:
                raise ForceFieldError('%s: fix cmap takes at most %d torsion maps (CMAP), of %d x %d points' % (m.name, MAPS, GRID, GRID))
            out['cmap'].append((number, t.atoms))
        if self.lj14 is None:
            links = m.distances(1)
            near = {i: [k for pair in links if i in pair for k in pair if k != i] for i in range(len(m.atoms))}
            for p in m.pairs:
                i, l = p.atoms
                j, k = next((j, k) for j in near[i] for k in near[j] if k != i and l in near[k])
                add('dihedral', (i, j, k, l), 'charmm', (0.0, 1, 0, self.weight()), 'pair')
        return out

    def held(self, m):
        """The bonds fix shake can hold: with hydrogen, in groups of one atom
        and at most three on it.  Larger ones (methane, ammonium) stay flexible."""
        if self.settings.constraints != 'h-bonds':
            return set()
        bonds = [t.atoms for t in m.bonds if any(m.atoms[i].name[:1].upper() == 'H' for i in t.atoms)]
        groups = []
        for pair in bonds:
            joined = [g for g in groups if any(set(pair) & set(b) for b in g)]
            groups = [g for g in groups if g not in joined] + [[pair] + [b for g in joined for b in g]]
        held = set()
        for g in groups:
            if len(g) <= 3 and set.intersection(*map(set, g)):
                held.update(g)
            else:
                atoms = sorted({i for b in g for i in b})
                self.loose.append('%s, atoms %s' % (m.name, '-'.join(str(i + 1) for i in atoms)))
        return held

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
        own, pme = self.lj14 is None, s.coulomb == 'pme'
        tip4p = '%d %d %d %d %s' % tuple(self.site[:4] + [num(self.site[4])]) if self.site else ''
        inner = s.rswitch
        # lj/gromacs and lj/mdf are GROMACS' own switched force and switched potential.
        if inner is not None:
            pairs = ['%s %s' % ('lj/gromacs' if s.switch == 'force' else 'lj/mdf', num(inner * 10, lj))]
            if self.site:
                pairs.append('tip4p/%s %s %s' % ('long' if pme else 'cut', tip4p, num(coul)))
            elif self.charged:
                pairs.append('coul/%s %s' % ('long' if pme else 'cut', num(coul)))
        elif self.site:
            pairs = ['lj/cut/tip4p/%s %s %s' % ('long' if pme else 'cut', tip4p, num(lj, coul))]
        elif self.charged:
            pairs = ['lj/cut/coul/%s %s' % ('long' if pme else 'cut', num(lj, coul))]
        else:
            pairs = ['lj/cut ' + num(lj)]
        if own:
            pairs.append(HOLDER + ' 0.1 0.2')
        self.pairstyles = pairs
        hybrid = len(pairs) > 1
        pair = ' '.join(['hybrid/overlay'] * hybrid + pairs)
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
        elif lj14:
            self.notes.append('the switching function also shifts the 1-4 terms: a constant energy, no force')
        modify = 'pair_modify ' + ' '.join(modify)
        self.pairdata, after = self.paircoeffs()
        # A restart file has no coefficients of a hybrid and not its tail correction: with the lines read again there.
        if hybrid:
            after.insert(0, modify)
        else:
            before.append(modify)
        for k, t in self.kinds.items():
            if len(t.styles()) > 1:
                after += ['%s_coeff %s' % (k, line) for line in t.lines()]
        if self.charged and pme:
            after.append('kspace_style pppm%s ' % ('/tip4p' if self.site else '') + num(self.accuracy))
        if self.shake_bonds:
            after.append('fix constraints all shake 1.0e-6 100 0 b ' + ' '.join(map(str, sorted(self.shake_bonds))) +
                         (' a ' + ' '.join(map(str, sorted(self.shake_angles))) if self.shake_angles else ''))
        return before, after

    def kept(self, rows):
        """The rows of a structure without those of the fourth sites."""
        out, first = [], 0
        for name, count in self.ff.system:
            size, keep = len(self.ff.molecules[name].atoms), len(self.molecules[name].atoms)
            for _ in range(count):
                out += rows[first:first + keep]
                first += size
        return out

    def cmap(self):
        """The text of lammps.cmap, or ''."""
        out = ['# torsion maps (CMAP), kcal/mol, by the shared force field description of ECCE']
        for values in list(self.maps) + [(0.0,) * GRID ** 2] * (MAPS - len(self.maps)):
            for row in range(GRID):
                out += ['', '# %d' % (row * 360 // GRID - 180)]
                points = [num(v / KJ_PER_KCAL) for v in values[row * GRID:(row + 1) * GRID]]
                out += [' '.join(points[i:i + 5]) for i in range(0, GRID, 5)]
        return '\n'.join(out) + '\n' if self.maps else ''

    def datacoefficients(self, types):
        """The lines that stand in the data file and not in the input."""
        return [] if len(types.styles()) > 1 else types.lines()

    def placed(self, positions, cell):
        return positions

    def data(self, positions, cell, velocities=None):
        """The text of the data file."""
        positions = self.placed(positions, cell)
        box = Box(cell)
        numbers = {t: i for i, t in enumerate(self.atomtypes, 1)}
        atoms, moving, terms = [], [], {k: [] for k in list(self.kinds) + ['cmap']}
        total = sum(count * len(self.ff.molecules[name].atoms) for name, count in self.ff.system)
        if total != len(positions):
            raise ForceFieldError('the structure has %d atoms, the topology %d' % (len(positions), total))
        positions, velocities = self.kept(positions), velocities and self.kept(velocities)
        total = len(positions)
        molecule = first = 0
        for name, count in self.ff.system:
            m = self.molecules[name]
            for _ in range(count):
                molecule += 1
                for i, a in enumerate(m.atoms, first):
                    atoms.append('%d %d %d %s %s' % (i + 1, molecule, numbers[self.atomtype(m, i - first)], num(a.charge),
                                                     ' '.join('%.6f' % x for x in box.place(positions[i]))))
                    if velocities:
                        moving.append('%d %s' % (i + 1, num(*box.place(velocities[i]))))
                for kind, rows in self.terms[name].items():
                    have = terms[kind]
                    have.extend('%d %d %s' % (len(have) + n, number, ' '.join(str(first + i + 1) for i in members))
                                for n, (number, members) in enumerate(rows, 1))
                first += len(m.atoms)
        out = ['LAMMPS data file from the shared force field description of ECCE', '', '%d atoms' % total]
        out += ['%d %ss' % (len(terms[k]), 'crossterm' if k == 'cmap' else k) for k in terms if terms[k]]
        out += ['%d atom types' % len(self.atomtypes)]
        out += ['%d %s types' % (len(t.rows), k) for k, t in self.kinds.items() if t.rows]
        out += [''] + box.lines()

        def section(title, rows):
            if rows:
                out.extend(['', title, ''] + rows)
        section('Masses', ['%d %s # %s' % (i, num(mass), t) for i, (t, mass) in enumerate((t[:2] for t in self.atomtypes), 1)])
        section('Pair Coeffs', self.pairdata)
        for k, t in self.kinds.items():
            section(k.capitalize() + ' Coeffs', self.datacoefficients(t))
        section('Atoms # full', atoms)
        section('Velocities', moving)
        for k in terms:
            section('CMAP' if k == 'cmap' else k.capitalize() + 's', terms[k])
        return '\n'.join(out) + '\n'

    def input(self, data='lammps.data'):
        """The lines before the run's own."""
        return '\n'.join(['# ' + n for n in self.notes] + self.before + self.fixes + ['read_data ' + data + self.reading] + self.after) + '\n'


def field(ff, settings, accuracy=1e-5):
    """The writer for these settings; a reaction field is Martini's."""
    if settings.coulomb == 'reaction-field':
        from lammps_martini import MartiniField
        return MartiniField(ff, settings)
    return LammpsForceField(ff, settings, accuracy)


def main(argv):
    if len(argv) != 5:
        sys.exit(__doc__)
    top, gro, mdp, folder = argv[1:]
    try:
        made = field(read_gromacs(top), read_mdp(mdp))
        positions, velocities, cell = read_gro(gro)
        text = made.data(positions, cell, velocities)
    except (ForceFieldError, ValueError, OSError) as e:
        sys.exit('lammps_molecules.py: %s' % e)
    Path(folder).mkdir(parents=True, exist_ok=True)
    (Path(folder) / 'lammps.data').write_text(text)
    for name, content in made.files.items():
        (Path(folder) / name).write_text(content)
    (Path(folder) / 'forcefield.lmpin').write_text(made.input())
    for note in made.notes:
        print('note: ' + note)


if __name__ == '__main__':
    main(sys.argv)
