#!/usr/bin/env python3
"""One description of a molecular force field, whichever MD program runs it (#1482).

ForceField holds what a program needs to know of the molecules, Settings what
it needs of the cutoffs and constraints.  Units and force constants are those
of GROMACS (nm, kJ/mol, degrees, k/2 x^2), so that its numbers are kept as they
are; each writer converts.  read_gromacs() fills it from a processed topology:

    gmx grompp -f x.mdp -c conf.gro -p topol.top -pp processed.top

Forms that are not known here are refused by name: a term left out would only
show as a wrong energy.  lammps_molecules.py writes LAMMPS files from it.
"""
import os
import shutil
import math
from collections import namedtuple
from pathlib import Path

KJ_PER_KCAL = 4.184

AtomType = namedtuple('AtomType', 'mass charge bonded sigma epsilon')
Atom = namedtuple('Atom', 'type name residue charge mass')
# form is one of the names in FORMS; atoms count from 0 within the molecule.
Term = namedtuple('Term', 'atoms form values')
Pair = namedtuple('Pair', 'atoms sigma epsilon')
Water = namedtuple('Water', 'atoms oh hh')
# A massless site, placed by three atoms of the molecule; form is GROMACS' function (1 or 4).
Site = namedtuple('Site', 'atom frame form values')

# Section and GROMACS function -> form, how many parameters.
FORMS = {
    ('bonds', '1'): ('harmonic', 2),               # b0, k
    ('angles', '1'): ('harmonic', 2),              # theta0, k
    ('angles', '2'): ('cosine-squared', 2),        # theta0, k/2 (cos - cos0)^2
    ('angles', '10'): ('restricted bending', 2),   # the same divided by sin^2
    ('angles', '5'): ('urey-bradley', 4),          # theta0, k, r13, kub
    ('dihedrals', '1'): ('periodic', 3),           # phase, k, n
    ('dihedrals', '9'): ('periodic', 3),
    ('dihedrals', '4'): ('periodic improper', 3),
    ('dihedrals', '2'): ('harmonic improper', 2),  # xi0, k
    ('dihedrals', '3'): ('ryckaert-bellemans', 6),  # C0 ... C5, psi = phi - 180
    ('dihedrals', '5'): ('fourier', 4),            # F1 ... F4 of OPLS
}
ATOMS = {'bonds': 2, 'pairs': 2, 'angles': 3, 'dihedrals': 4}
VIRTUAL = ' (virtual sites). Prepare the system with water of three or four sites (SPC/E, TIP3P, TIP4P) and without virtual hydrogens'
REFUSED = {
    'position_restraints': ' (position restraints). Use the folder of a run without them',
    'virtual_sites2': VIRTUAL, 'virtual_sites4': VIRTUAL, 'virtual_sitesn': VIRTUAL,
}
# The masses of Martini's bead types (tiny, small, regular; 45 of its first set).
BEAD_MASSES = (36, 45, 54, 72)
# Without a meaning for the energy of the molecules that are read.
IGNORED = {'system', 'constrainttypes', 'implicit_genborn_params'}


class ForceFieldError(Exception):
    pass


class MissingInclude(ForceFieldError):
    pass


class Molecule:
    def __init__(self, name, nrexcl):
        self.name, self.nrexcl = name, nrexcl
        self.atoms, self.bonds, self.angles, self.dihedrals, self.pairs = [], [], [], [], []
        self.exclusions = set()      # (i, j), i < j, beyond those from nrexcl
        self.cmaps = []              # Term: five atoms, the map row by row from -180 degrees
        self.water = None            # rigid water; three atoms
        self.constraints = []        # Term: two atoms, 'bond' or 'no bond' (makes no exclusion), (length,)
        self.sites = []              # Site

    def distances(self, limit):
        """{(i, j): bonds between them}, i < j, up to LIMIT bonds."""
        near = {i: set() for i in range(len(self.atoms))}
        links = [t.atoms for t in self.bonds] + [t.atoms for t in self.constraints if t.form == 'bond']
        if self.water:
            o, h1, h2 = self.water.atoms
            links += [(o, h1), (o, h2)]
        for i, j in links:
            near[i].add(j)
            near[j].add(i)
        found = {}
        for start in near:
            seen, edge = {start}, {start}
            for d in range(1, limit + 1):
                edge = {k for i in edge for k in near[i]} - seen
                seen |= edge
                found.update({(start, k): d for k in edge if start < k})
        return found

    def excluded(self):
        """The pairs left out of the nonbonded sum (1-4 terms come on top)."""
        return set(self.distances(self.nrexcl)) | self.exclusions


class ForceField:
    def __init__(self):
        self.combination = 'arithmetic'      # of sigma; epsilon is always geometric
        self.fudge_lj = self.fudge_qq = 1.0
        self.types = {}
        self.numbers = {}                    # type name -> atomic number, where given
        self.overrides = {}                  # frozenset of type names -> (sigma, epsilon)
        self.molecules = {}
        self.system = []                     # (molecule name, count)

    def beads(self):
        """Whether every particle is a Martini bead: such a system has settings of its own."""
        return all(self.types[a.type].mass in BEAD_MASSES for name, _ in self.system for a in self.molecules[name].atoms)

    def hydrogen(self, atom):
        """By element, not by name: 1HB is one and HG may be mercury.  Without an
        atomic number by mass, which repartitioning brings up to 4.03."""
        number = self.numbers.get(atom.type)
        return number == 1 if number else 0 < atom.mass < 4.1

    def lj(self, a, b):
        """(sigma, epsilon) between two atom types."""
        given = self.overrides.get(frozenset((a, b)))
        if given:
            return given
        s, t = self.types[a], self.types[b]
        sigma = (s.sigma + t.sigma) / 2 if self.combination == 'arithmetic' else math.sqrt(s.sigma * t.sigma)
        return sigma, math.sqrt(s.epsilon * t.epsilon)


def library():
    """The folders with GROMACS' force fields on this machine."""
    folders = [Path(d) for d in os.environ.get('GMXLIB', '').split(':') if d]
    if os.environ.get('GMXDATA'):
        folders += [Path(os.environ['GMXDATA']) / 'top', Path(os.environ['GMXDATA']) / 'gromacs/top']
    gmx = next(filter(None, map(shutil.which, ('gmx', 'gmx_mpi', 'gmx_d'))), None)
    if gmx:
        folders.append(Path(gmx).resolve().parent.parent / 'share/gromacs/top')
    return folders + share_folders() + shipped_library()


def share_folders():
    """The share folders of an installed GROMACS.  ECCE_GROMACS_SHARE, when set
    (even empty), replaces them, so a test can stand in for a machine without
    GROMACS on one that has it."""
    given = os.environ.get('ECCE_GROMACS_SHARE')
    if given is not None:
        return [Path(d) for d in given.split(os.pathsep) if d]
    return [Path('/usr/share/gromacs/top'), Path('/usr/local/gromacs/share/gromacs/top')]


def shipped_library():
    """ECCE's copy of GROMACS's force-field folders (third_party/gromacs-top,
    installed as data/gromacs-top), so a topology can be read without GROMACS.
    Last in library(): an installed GROMACS keeps giving the same results."""
    here = Path(__file__).resolve().parent.parent.parent
    roots = [Path(os.environ['ECCE_HOME'])] if os.environ.get('ECCE_HOME') else []
    found = []
    for root in roots + [here]:
        for sub in ('data/gromacs-top', 'third_party/gromacs-top'):
            d = root / sub
            if (d / 'oplsaa.ff' / 'forcefield.itp').is_file() and d not in found:
                found.append(d)
    return found


def lines(path, defines):
    """A topology's active lines, comments off, includes read in place."""
    active = []
    text = Path(str(path)).read_text(encoding='utf-8', errors='replace').replace('\\\n', ' ')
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
            name = word[1].strip('"<>')
            found = [d / name for d in [Path(str(path)).parent] + library() if (d / name).is_file()]
            if not found:
                raise MissingInclude('%s names %s' % (Path(str(path)).name, name))
            for part in lines(found[0], defines):
                yield part
        elif not word:
            yield ' '.join(defines.get(w) or w for w in line.split())


def isInt(word):
    try:
        int(word)
    except ValueError:
        return False
    return True


class _Reader:
    """Collects the rows first: only molecules that are in the system have to
    be understood, a force field may bring others along."""

    def __init__(self, path):
        self.ff = ForceField()
        self.parameters = {}         # (section, function group) -> [(types, [values, ...])]
        self.pairtypes = {}
        self.maps = {}
        self.raw = {}
        rows, section, name = [], None, None
        for line in lines(path, {}):
            if line.startswith('['):
                section = line.strip('[] ').lower()
            elif section and not line.startswith('*'):       # the banner of the AMBER files
                rows.append((section, line.split()))
        for section, w in rows:
            if section == 'defaults':
                self.defaults(w)
            elif section == 'atomtypes':
                self.atomtype(w)
            elif section == 'nonbond_params':
                self.known('nonbond_params', w[2])
                self.ff.overrides[frozenset(w[:2])] = self.sigmaEpsilon(w[3:5], ' '.join(w[:2]))
            elif section == 'pairtypes':
                self.known('pairtypes', w[2])
                self.pairtypes[frozenset(w[:2])] = self.sigmaEpsilon(w[3:5], ' '.join(w[:2]))
            elif section in ('bondtypes', 'angletypes', 'dihedraltypes'):
                self.parameter(section[:-5] + 's', w)
            elif section == 'cmaptypes':
                self.known('cmaptypes', w[5])
                size = int(w[6]) * int(w[7])
                if w[6] != w[7] or len(w) != 8 + size:
                    raise ForceFieldError('the torsion map (CMAP) of %s is incomplete' % ' '.join(w[:5]))
                self.maps[tuple(w[:5])] = tuple(float(x) for x in w[8:])
            elif section == 'moleculetype':
                name = w[0]
                self.raw[name] = [('moleculetype', w)]
            elif section == 'molecules':
                self.ff.system.append((w[0], int(w[1])))
            elif section == 'intermolecular_interactions':
                raise ForceFieldError('[ intermolecular_interactions ] are not converted')
            elif section in IGNORED:
                continue
            elif name:
                self.raw[name].append((section, w))
            else:
                raise ForceFieldError('the section [ %s ] is not converted' % section)
        if not self.ff.system:
            raise ForceFieldError('the topology has no [ molecules ]: is it the file "gmx grompp -pp" writes?')
        for used, _ in self.ff.system:
            if used not in self.raw:
                raise ForceFieldError('the molecule %s has no [ moleculetype ]' % used)
            if used not in self.ff.molecules:
                self.ff.molecules[used] = self.molecule(self.raw[used])

    def defaults(self, w):
        if w[0] != '1':
            raise ForceFieldError('the Buckingham potential ([ defaults ] nbfunc %s) is not converted' % w[0])
        if w[1] not in ('1', '2', '3'):
            raise ForceFieldError('the combination rule %s is not known' % w[1])
        self.rule = w[1]
        self.ff.combination = 'arithmetic' if w[1] == '2' else 'geometric'
        self.generate = len(w) > 2 and w[2].lower() == 'yes'
        self.ff.fudge_lj = float(w[3]) if len(w) > 3 else 1.0
        self.ff.fudge_qq = float(w[4]) if len(w) > 4 else 1.0

    def known(self, section, function):
        if function != '1':
            raise ForceFieldError('[ %s ] function %s is not converted' % (section, function))

    def sigmaEpsilon(self, words, what):
        if len(words) < 2:
            raise ForceFieldError('the Lennard-Jones parameters of %s are incomplete' % what)
        a, b = float(words[0]), float(words[1])
        if self.rule != '1':
            if a < 0:
                raise ForceFieldError('the negative sigma of %s (GROMACS: repulsion only) is not converted' % what)
            return a, b
        if a == 0 and b == 0:        # rule 1 gives C6 and C12
            return 0.0, 0.0
        if a <= 0 or b <= 0:
            raise ForceFieldError('%s has only one of C6 and C12, which is no Lennard-Jones term' % what)
        return (b / a) ** (1 / 6), a * a / 4 / b

    def atomtype(self, w):
        # name [bonded type] [atomic number] mass charge ptype V W
        if len(w) < 6 or w[-3] not in ('A', 'S', 'V', 'D'):
            raise ForceFieldError('the atom type %s has a form that is not converted' % w[0])
        extra = [x for x in w[1:-5] if not isInt(x)]
        sigma, epsilon = self.sigmaEpsilon(w[-2:], w[0])
        self.ff.numbers.update({w[0]: int(x) for x in w[1:-5] if isInt(x)})
        self.ff.types[w[0]] = AtomType(float(w[-5]), float(w[-4]), extra[0] if extra else w[0], sigma, epsilon)

    def parameter(self, section, w):
        count = next((i for i, x in enumerate(w) if i >= 2 and isInt(x)), None)
        if count is None:
            raise ForceFieldError('a line of [ %stypes ] has no function: %s' % (section[:-1], ' '.join(w)))
        types, function, values = tuple(w[:count]), w[count], w[count + 1:]
        if section == 'dihedrals' and count == 2:
            # Two types name the inner atoms, those of an improper the outer.
            types = (types[0], 'X', 'X', types[1]) if function in ('2', '4') else ('X',) + types + ('X',)
        form = FORMS.get((section, function), (section + ' ' + function,))[0]
        rows = self.parameters.setdefault((section, form), [])
        for have, sets in rows:
            if have in (types, types[::-1]):
                if function == '9':
                    sets.append(values)
                else:
                    sets[:] = [values]
                return
        rows.append((types, [values]))

    def lookup(self, section, form, types):
        """The parameter sets of TYPES: the match with the fewest wildcards,
        the first of equals, as grompp chooses."""
        best, fewest = None, 5
        for pattern, sets in self.parameters.get((section, form), []):
            for p in (pattern, pattern[::-1]):
                wild = p.count('X')
                if wild < fewest and all(a in ('X', b) for a, b in zip(p, types)):
                    best, fewest = sets, wild
        return best

    def molecule(self, rows):
        head = rows[0][1]
        m = Molecule(head[0], int(head[1]))
        ff = self.ff
        for section, w in rows[1:]:
            where = '%s, [ %s ] %s' % (m.name, section, ' '.join(w[:5]))
            if section == 'atoms':
                if w[1] not in ff.types:
                    raise ForceFieldError('%s: the atom type %s is not defined' % (where, w[1]))
                if len(w) > 8:
                    raise ForceFieldError(where + ': a second state (free energy) is not converted')
                t = ff.types[w[1]]
                m.atoms.append(Atom(w[1], w[4], w[3], float(w[6]) if len(w) > 6 else t.charge,
                                    float(w[7]) if len(w) > 7 else t.mass))
            elif section == 'exclusions':
                i = int(w[0]) - 1
                m.exclusions |= {(min(i, j), max(i, j)) for j in (int(x) - 1 for x in w[1:]) if i != j}
            elif section == 'settles':
                self.known(where, w[1])
                o = int(w[0]) - 1
                m.water = Water((o, o + 1, o + 2), float(w[2]), float(w[3]))
            elif section == 'cmap':
                self.known(where, w[5])
                atoms = tuple(int(x) - 1 for x in w[:5])
                types = tuple(ff.types[m.atoms[i].type].bonded for i in atoms)
                if types not in self.maps:
                    raise ForceFieldError('%s: the force field has no torsion map (CMAP) for %s' % (where, '-'.join(types)))
                m.cmaps.append(Term(atoms, 'cmap', self.maps[types]))
            elif (section == 'virtual_sites3' and m.water) or (
                    section in ('constraints', 'virtual_sites3') and all(ff.types[a.type].mass in BEAD_MASSES for a in m.atoms)):
                self.rigid(m, section, w, where)
            elif section in ATOMS:
                n = ATOMS[section]
                atoms = tuple(int(x) - 1 for x in w[:n])
                if section == 'pairs':
                    self.known(where + ':', w[n])
                    m.pairs.append(self.pair(m, atoms, w[n + 1:], where))
                    continue
                if (section, w[n]) not in FORMS:
                    raise ForceFieldError('%s: function %s is not converted' % (where, w[n]))
                form, count = FORMS[section, w[n]]
                sets = [w[n + 1:]] if len(w) > n + 1 else self.lookup(
                    section, form, [ff.types[m.atoms[i].type].bonded for i in atoms])
                if not sets:
                    raise ForceFieldError('%s: the force field has no parameters for %s' % (
                        where, '-'.join(ff.types[m.atoms[i].type].bonded for i in atoms)))
                getattr(m, section).extend(Term(atoms, form, self.values(v, count, form, where)) for v in sets)
            else:
                raise ForceFieldError('%s: the section [ %s ] is not converted%s' % (m.name, section, REFUSED.get(section, '')))
        if m.water:
            self.fourth(m)
        return m

    def fourth(self, m):
        """Refuses water that is neither three atoms nor these with the charge of O on a fourth site."""
        if len(m.atoms) != 3 + len(m.sites) or len(m.sites) > 1:
            raise ForceFieldError('%s: only water with three or four sites is converted, this one has %d' % (m.name, len(m.atoms)))
        if not m.sites:
            return
        site = m.sites[0]
        if (m.water.atoms != (0, 1, 2) or site.atom != 3 or site.frame != (0, 1, 2) or site.form != 1
                or site.values[0] != site.values[1] or m.atoms[0].charge or m.atoms[3].mass
                or self.ff.types[m.atoms[3].type].epsilon):
            raise ForceFieldError('%s: this is not TIP4P water: O without charge, and a fourth site on the bisector '
                                  'with nothing but charge' % m.name)

    def rigid(self, m, section, w, where):
        if section == 'constraints':
            if w[2] not in ('1', '2') or len(w) < 4:
                raise ForceFieldError(where + ': this constraint is not converted (function 1 or 2 with its length is)')
            m.constraints.append(Term((int(w[0]) - 1, int(w[1]) - 1), 'bond' if w[2] == '1' else 'no bond', (float(w[3]),)))
            return
        count = {'1': 2, '4': 3}.get(w[4])
        if not count or len(w) < 5 + count:
            raise ForceFieldError(where + ': of the virtual sites on three beads only functions 1 and 4 are converted')
        m.sites.append(Site(int(w[0]) - 1, tuple(int(x) - 1 for x in w[1:4]), int(w[4]), tuple(float(x) for x in w[5:5 + count])))

    def values(self, words, count, form, where):
        v = tuple(float(x) for x in words)
        # A repeated set is the second state of a free-energy run; the
        # multiplicity is not repeated.
        second = v[count:]
        if len(v) < count or (second and second != v[:len(second)]):
            raise ForceFieldError('%s: %d parameters where a %s term has %d' % (where, len(v), form, count))
        return v[:count]

    def pair(self, m, atoms, words, where):
        a, b = (m.atoms[i].type for i in atoms)
        if words:
            return Pair(atoms, *self.sigmaEpsilon(words, where))
        given = self.pairtypes.get(frozenset((a, b)))
        if given:
            return Pair(atoms, *given)
        if not self.generate:
            raise ForceFieldError('%s: no [ pairtypes ] for %s-%s and gen-pairs is off' % (where, a, b))
        sigma, epsilon = self.ff.lj(a, b)
        return Pair(atoms, sigma, epsilon * self.ff.fudge_lj)


def read_gromacs(path):
    """The ForceField of a processed GROMACS topology."""
    return _Reader(path).ff


def prepared(where):
    """(ForceField, topology, structure) of a folder in which ECCE prepared or ran
    a GROMACS system, or of one topology and the structures beside it."""
    where = Path(str(where)).expanduser()
    if where.is_dir():
        folder = where
        # ecce_pp.top last: it has the run's position restraints in it.
        tops = [folder / 'topol.top'] + sorted(folder.glob('*.gmxtop')) + [folder / 'ecce_pp.top']
        tops = [t for t in tops if t.is_file()] or sorted(folder.glob('*.top'))
    else:
        folder, tops = where.parent, [where] if where.is_file() else []
    if not tops:
        raise ForceFieldError('there is no GROMACS topology in %s; name the folder of a GROMACS Prepare, '
                              'Optimize or Dynamics on this machine' % where)
    for top in tops:
        try:
            ff = read_gromacs(top)
            break
        except MissingInclude as e:
            missing = e
    else:
        raise ForceFieldError('%s, a force field file that is neither in the folder, nor in an installed GROMACS, nor among '
                              'the force fields that come with ECCE. Put it beside the topology, or name the folder of a '
                              'GROMACS run made after the Prepare: its ecce_pp.top has the whole force field' % missing)
    count = sum(n * len(ff.molecules[name].atoms) for name, n in ff.system)

    def fits(gro):
        with gro.open(encoding='utf-8', errors='replace') as handle:
            handle.readline()
            return handle.readline().strip() == str(count)
    # A run's folder has the structure it began with and the one it ended with.
    gros = [g for g in folder.glob('*.gro') if g.name != 'view.gro' and fits(g)]
    if not gros:
        raise ForceFieldError('no .gro structure in %s has the %d atoms of %s' % (folder, count, top.name))
    return ff, top, max(gros, key=lambda g: (g.name == 'confout.gro', g.stat().st_mtime, g.name))


class Settings:
    """Cutoffs, long-range terms and constraints; the defaults are GROMACS'."""

    def __init__(self, **given):
        self.coulomb = 'pme'            # or 'cut-off', 'reaction-field'
        self.epsilon_r = 1.0            # the reaction field has an infinite one beyond the cutoff
        self.rcoulomb = self.rvdw = 1.0
        self.rswitch = None             # where a switching function of the LJ term begins
        self.switch = 'force'           # what it acts on; or 'potential'
        self.shift = True               # LJ energy zero at the cutoff
        self.tail = False               # dispersion correction
        self.constraints = 'none'       # or 'h-bonds'; rigid water always is
        for key, value in given.items():
            if not hasattr(self, key):
                raise TypeError('Settings has no ' + key)
            setattr(self, key, value)


def martini():
    """The Settings Martini 3 was made with (martini_v3.0_prod.mdp); its beads mean nothing with others."""
    return Settings(coulomb='reaction-field', epsilon_r=15.0, rcoulomb=1.1, rvdw=1.1)


def read_mdp(path, left=None):
    """The Settings in a GROMACS .mdp file.  What has no counterpart is an error,
    or is added to the list LEFT and stays at the default of Settings."""
    mdp = {}
    for raw in Path(str(path)).read_text(encoding='utf-8', errors='replace').splitlines():
        key, eq, value = raw.split(';')[0].partition('=')
        if eq and value.strip():
            mdp[key.strip().lower().replace('_', '-')] = value.strip().lower()

    def one(key, default, offered):
        # GROMACS reads h-bonds, h_bonds and hbonds alike.
        value = mdp.get(key, default)
        plain = value.replace('-', '').replace('_', '')
        if plain not in offered:
            if left is None:
                raise ForceFieldError('%s = %s is not converted' % (key, value))
            left.append('%s = %s' % (key, value))
            return None
        return offered[plain]
    s = Settings()
    # Leniently PME only: GROMACS' cut-off is a reaction field too, and both need beads (lammps_martini).
    s.coulomb = one('coulombtype', 'cut-off', {'pme': 'pme', 'cutoff': 'cut-off', 'reactionfield': 'reaction-field'} if left is None else
                    {'pme': 'pme'}) or 'pme'
    s.epsilon_r = float(mdp.get('epsilon-r', 1))
    if left is not None and s.epsilon_r != 1:
        left.append('epsilon-r = %g' % s.epsilon_r)
        s.epsilon_r = 1.0
    if s.coulomb == 'reaction-field':
        one('epsilon-rf', '0', {'0': 0, '0.0': 0, 'inf': 0})
    elif s.epsilon_r != 1:
        raise ForceFieldError('epsilon-r = %g without a reaction field is not converted' % s.epsilon_r)
    one('vdwtype', 'cut-off', {'cutoff': 0})
    s.rcoulomb, s.rvdw = float(mdp.get('rcoulomb', 1)), float(mdp.get('rvdw', 1))
    modifier = one('vdw-modifier', 'potential-shift', {
        'potentialshift': 'shift', 'potentialshiftverlet': 'shift', 'none': '',
        'forceswitch': 'force', 'potentialswitch': 'potential'})
    s.shift = modifier == 'shift'
    if modifier in ('force', 'potential'):
        s.rswitch, s.switch = float(mdp.get('rvdw-switch', 0)), modifier
    s.tail = one('dispcorr', 'no', {'no': False, 'ener': True, 'enerpres': True})
    if left is None:
        s.constraints = one('constraints', 'none', {'none': 'none', 'hbonds': 'h-bonds'})
    elif s.tail and s.rswitch is not None:
        left.append('dispcorr with a switched Lennard-Jones term')
        s.tail = False
    return s


def run_settings(top):
    """(Settings, file name, what was left out) of the .mdp beside the topology TOP; None without one.
    Of several the newest, as for the structure: the last run."""
    files = sorted(top.parent.glob('*.mdp'), key=lambda f: (f.stat().st_mtime, f.name == 'mdout.mdp', f.name), reverse=True)
    if not files:
        return None
    left = []
    settings = read_mdp(files[0], left)

    def other(path):
        try:
            return vars(read_mdp(path, [])) != vars(settings)
        except ValueError:
            return True
    differ = [f.name for f in files[1:] if other(f)]
    if differ:
        left.append('the other settings of ' + ', '.join(differ))
    return settings, files[0].name, left
