"""What can be wrong with a GROMACS run and needs no GROMACS to see.

check() looks at the staged files (topol.top, conf.gro, the .mdp, an index
file) and prepare() at a Prepare recipe.  Each returns [(sentence, seen)];
seen is true when grompp reports the same itself.  gromacs.launchpp is the only
caller, for Launch and for Verify.  Anything that cannot be decided here is left
to grompp: a false warning teaches people to ignore the true ones.
"""
import glob
import math
import os
import re

import gmx_beads
import gmx_run_lines

# Force fields that come with GROMACS: not here is no error.
OWN_FF = re.compile(r'^(amber[\w-]*|charmm27|gromos\d\d[ab]\d|oplsaa)\.ff/', re.I)
AMINO = set('ALA ARG ARGN ASN ASN1 ASP ASPH ASPP ASH CYS CYS1 CYS2 CYSH CYX CYM GLN GLU GLUH GLUP GLH GLY HIS HIS1 '
            'HISA HISB HISH HISD HISE HISP HID HIE HIP HSD HSE HSP ILE LEU LYS LYSH LYN LSN MET PHE PRO SER THR TRP '
            'TYR VAL ACE NME NMA NH2 NAC CT3'.split())
WATER = set('SOL WAT HOH TIP3 TIP4 TP3 SPC W PW'.split())
IONS = {'NA': 1, 'NA+': 1, 'K': 1, 'K+': 1, 'LI': 1, 'RB': 1, 'CS': 1, 'SOD': 1, 'POT': 1, 'CL': -1, 'CL-': -1,
        'BR': -1, 'F': -1, 'I': -1, 'CLA': -1, 'MG': 2, 'CA': 2, 'CAL': 2, 'ZN': 2, 'BA': 2, 'SR': 2}
RUNS = ('md', 'md-vv', 'md-vv-avek', 'sd', 'bd')
INTEGRATORS = RUNS + ('steep', 'cg', 'l-bfgs', 'nm', 'tpi', 'tpic', 'mimic')
# Atoms of minerals: their sheets have contacts, not bonds, in the topology.
MINERAL = re.compile(r'^(si|al|mg|fe|ti|zr|zn|ca|li|mn|st|ao|at|mgo|obos|ob|oh)', re.I)


def read_mdp(path):
    """The settings as grompp reads them: - and _ alike, any case, the last one wins."""
    found = {}
    with open(path, encoding='latin-1') as f:
        for line in f:
            key, eq, value = line.split(';')[0].partition('=')
            if eq:
                found[key.strip().lower().replace('_', '-')] = value.strip()
    return found


def num(text, default=0.0):
    try:
        return float(text.split()[0])
    except (AttributeError, IndexError, ValueError):
        return default


def values(text):
    out = []
    for word in (text or '').split():
        try:
            out.append(float(word))
        except ValueError:
            return []
    return out


class Gro:
    """names, residues and positions (nm) of conf.gro, its box, and if it has velocities."""

    def __init__(self, path):
        with open(path, encoding='latin-1') as f:
            lines = f.read().splitlines()
        count = int(lines[1])
        rows = lines[2:2 + count]
        self.residues = [r[5:10].strip() for r in rows]
        self.numbers = [r[:5] for r in rows]
        self.moving = bool(rows) and len(rows[0].split('.')) > 6
        self.xyz, box = gmx_beads.read_gro(path)
        self.xyz = [[x / 10 for x in r] for r in self.xyz]
        self.box = [[x / 10 for x in v] for v in box]

    def room(self):
        """The longest cutoff GROMACS allows in the box; 0 without a box."""
        a, b, c = self.box
        return min([0.5 * math.sqrt(sum(x * x for x in v)) for v in self.box] +
                   [a[0], b[1] - abs(c[1]), c[2]])


class Top:
    """Molecules of the topology: atoms (name, charge, mass), bonds, what holds them rigid."""

    def __init__(self, path, defined):
        self.missing, self.content = [], []
        self.molecules, self.restrained = {}, False
        mol = None
        for section, w in gmx_beads.preprocessed(path, set(defined), missing=self.missing):
            section = section.lower()
            if section == 'moleculetype':
                mol = self.molecules.setdefault(w[0], dict(atoms=[], bonds=[], rigid=False))
            elif section == 'molecules':
                self.content.append((w[0], int(w[1])))
            elif mol is None:
                continue
            elif section == 'atoms':
                mol['atoms'].append((w[4], float(w[6]) if len(w) > 6 else None,
                                     float(w[7]) if len(w) > 7 else None))
            elif section in ('bonds', 'constraints'):
                mol['bonds'].append((int(w[0]) - 1, int(w[1]) - 1))
            elif section == 'settles':
                mol['rigid'] = True
                mol['settles'] = [float(x) for x in w[2:4]]
            elif section == 'position_restraints':
                self.restrained = True


def size_and_charge(top, gro):
    """(atoms, charge) of the topology; None for one that cannot be known here."""
    atoms, charge = 0, 0.0
    for name, count in top.content:
        mol = top.molecules.get(name)
        if mol and mol['atoms']:
            atoms += count * len(mol['atoms'])
            q = [a[1] for a in mol['atoms']]
            charge = None if charge is None or None in q else charge + count * sum(q)
        elif name in gro.residues:
            # From GROMACS's own library: counted by its residues.
            kept = [i for i, r in enumerate(gro.residues) if r == name]
            runs = sum(1 for i in kept if i == 0 or (gro.numbers[i], gro.residues[i]) !=
                       (gro.numbers[i - 1], gro.residues[i - 1]))
            if runs != count:
                return None, None
            atoms += len(kept)
            q = 0 if name in WATER else IONS.get(name.upper())
            charge = None if charge is None or q is None else charge + count * q
        elif count:
            return None, None
    return atoms, charge


def endless(top, gro):
    """True: a molecule is bonded to itself through the box wall.  False: none is.
    None: not known (a mineral, or molecules without bonds in the topology)."""
    known, start = True, 0
    for name, count in top.content:
        mol = top.molecules.get(name)
        if not mol or not mol['atoms']:
            if name not in WATER and name.upper() not in IONS:
                return None
            start += count if name.upper() in IONS else sum(1 for r in gro.residues if r == name)
            continue
        n = len(mol['atoms'])
        if n > 1 and not mol['rigid']:
            if (not mol['bonds'] or any(MINERAL.match(a[0]) and not a[0].upper().startswith('CA')
                                        for a in mol['atoms'])) and name not in WATER:
                known = False
            elif crosses(mol, gro, start):
                return True
        start += n * count
    return False if known else None


def crosses(mol, gro, start):
    """Goes along the bonds of one molecule; back at an atom in another cell, it is endless."""
    near = {}
    for i, j in mol['bonds']:
        near.setdefault(i, []).append(j)
        near.setdefault(j, []).append(i)
    where = {}
    for first in near:
        if first in where:
            continue
        where[first], todo = (0, 0, 0), [first]
        while todo:
            i = todo.pop()
            for j in near[i]:
                d = [b - a for a, b in zip(gro.xyz[start + i], gro.xyz[start + j])]
                cell = list(where[i])
                for k in (2, 1, 0):
                    turns = round(d[k] / gro.box[k][k]) if gro.box[k][k] else 0
                    d = [x - turns * v for x, v in zip(d, gro.box[k])]
                    cell[k] -= turns
                if j not in where:
                    where[j] = tuple(cell)
                    todo.append(j)
                elif where[j] != tuple(cell):
                    return True
    return False


def read_ndx(path):
    groups, name = {}, None
    with open(path, encoding='latin-1') as f:
        for line in f:
            head = re.match(r'\s*\[\s*(.*?)\s*\]', line)
            if head:
                name = head[1].lower()
                groups[name] = []
            elif name:
                groups[name] += [int(x) - 1 for x in line.split(';')[0].split()]
    return groups


def group_known(name, groups, gro):
    """Whether grompp finds the group: in the index file, or among those it makes itself."""
    low = name.lower()
    if groups is not None:
        return low in groups
    found = set(gro.residues)
    protein = bool(found & AMINO)
    water = bool(found & WATER)
    if low in ('system', 'other', 'rest') or low in (r.lower() for r in found):
        return True
    if low in ('water', 'non-water', 'sol'):
        return water
    if low in ('ion', 'water_and_ions'):
        return water or any(r.upper() in IONS for r in found)
    if low in ('protein', 'protein-h', 'c-alpha', 'backbone', 'mainchain', 'mainchain+cb', 'mainchain+h',
               'sidechain', 'sidechain-h', 'prot-masses', 'non-protein'):
        return protein
    # Nucleic acids and what else GROMACS knows by its own tables.
    return low in ('dna', 'rna')


def mdp_checks(m):
    """The run settings against each other."""
    say = []
    kind = (m.get('integrator') or 'md').lower()
    if kind not in INTEGRATORS:
        say.append(('GROMACS has no integrator named %s.' % kind, True))
    rc, rv = num(m.get('rcoulomb'), 1.0), num(m.get('rvdw'), 1.0)
    pme = m.get('coulombtype', 'cut-off').lower().startswith(('pme', 'p3m'))
    if rc != rv and not (pme and rc > rv):
        say.append(('The Coulomb cutoff (%g nm) and the van der Waals cutoff (%g nm) must be the same.' % (rc, rv), True))
    calc = int(num(m.get('nstcalcenergy'), 100))
    if 'nstcalcenergy' in m and calc > 0 and int(num(m.get('nstenergy'), 1000)) % calc:
        say.append(('The interval of the energies (nstenergy = %s) must be a multiple of nstcalcenergy = %d.'
                    % (m.get('nstenergy', '1000'), calc), True))
    if kind not in RUNS:
        return say
    dt = num(m.get('dt'), 0.001)
    if int(num(m.get('nsteps'), 0)) == 0:
        say.append(('The run has 0 steps, so nothing will move.', False))
    if dt <= 0:
        say.append(('The time step must be above 0 ps.', True))
    if m.get('continuation', 'no').lower() == 'yes' and m.get('gen-vel', 'no').lower() == 'yes':
        say.append(('The run continues an earlier one and also makes new velocities: choose one of the two.', False))
    tc = m.get('tcoupl', 'no').lower()
    groups = m.get('tc-grps', '').split()
    if tc != 'no' or kind in ('sd', 'bd'):
        for key, what in (('tau-t', 'coupling times (tau-t)'), ('ref-t', 'temperatures (ref-t)')):
            if len(values(m.get(key))) != len(groups):
                say.append(('Temperature coupling has %d group%s but %d %s: give one for each group.' %
                            (len(groups), '' if len(groups) == 1 else 's', len(values(m.get(key))), what), True))
    if tc == 'nose-hoover':
        least = 20 * dt * max(1, num(m.get('nsttcouple'), 1))
        short = [t for t in values(m.get('tau-t')) if 0 < t < least * 0.999]
        if short:
            say.append(('The temperature coupling time (%g ps) is too short for Nosé-Hoover: use at least %g ps.'
                        % (min(short), least), True))
    pc = m.get('pcoupl', 'no').lower()
    # The run-control dialog has NVE, NVT and NPT only (#1483); an older task
    # with a barostat alone is refused, not given a thermostat silently.
    if pc != 'no' and tc == 'no' and kind not in ('sd', 'bd'):
        say.append(('Pressure coupling needs temperature coupling: choose NPT (both) or NVT or NVE '
                    'in the run control.', True))
    if any(a.lower() not in ('no', '') for a in m.get('annealing', 'no').split()):
        times, backwards = values(m.get('annealing-time')), False
        for n in values(m.get('annealing-npoints')):
            group, times = times[:int(n)], times[int(n):]
            backwards = backwards or any(b < a for a, b in zip(group, group[1:]))
        if backwards:
            say.append(('The annealing starts after it ends (annealing-time = %s ps): start it earlier '
                        'or hold fewer steps after the change.' % m.get('annealing-time'), True))
    if pc != 'no':
        need = {'isotropic': 1, 'semiisotropic': 2, 'surface-tension': 2, 'anisotropic': 6}.get(
            m.get('pcoupltype', 'isotropic').lower())
        for key, what in (('ref-p', 'pressures (ref-p)'), ('compressibility', 'compressibilities')):
            if need and len(values(m.get(key))) != need:
                say.append(('%s pressure coupling needs %d %s, and %d are given.' % (
                    m.get('pcoupltype', 'isotropic').capitalize(), need, what, len(values(m.get(key)))), True))
        if pc != 'berendsen' and 'nstpcouple' in m and num(m['nstpcouple']) > 0:
            least = 20 * dt * num(m['nstpcouple'])
            if num(m.get('tau-p'), 5) < least * 0.999:
                say.append(('The pressure coupling time (%g ps) is too short for coupling every %s steps: '
                            'use at least %g ps.' % (num(m.get('tau-p'), 5), m['nstpcouple'], least), True))
    return say


def group_checks(m, groups, gro):
    say, wanted = [], {}
    for key in ('tc-grps', 'comm-grps', 'freezegrps', 'energygrps', 'acc-grps', 'compressed-x-grps'):
        for name in m.get(key, '').split():
            wanted.setdefault(name, key)
    if m.get('pull', 'no').lower() == 'yes':
        for key in m:
            if re.match(r'pull-group\d+-name$', key) and m[key]:
                wanted.setdefault(m[key], key)
    for name in wanted:
        if not group_known(name, groups, gro):
            say.append(('The settings use the group %s, which is not %s.' % (
                name, 'in the index file' if groups is not None else 'in the structure'), True))
    names = m.get('tc-grps', '').lower().split()
    if not say and groups is not None and m.get('tcoupl', 'no').lower() != 'no' and names:
        held = [i for g in names for i in groups[g]]
        if len(set(held)) < len(held):
            say.append(('The groups of the temperature coupling share atoms: each atom may be in one only.', True))
        elif len(held) < len(gro.xyz):
            say.append(('%d of the %d atoms are in no temperature coupling group.' % (
                len(gro.xyz) - len(held), len(gro.xyz)), True))
    return say


def pull_checks(m, groups, gro):
    """Where the spring of a pull begins and ends.

    GROMACS puts it at init (plus the distance in conf.gro with start = yes) + rate*t,
    t being the run's clock, and stops when the distance passes 0.49 of the box.
    """
    say = []
    if m.get('pull', 'no').lower() != 'yes':
        return say
    dt = num(m.get('dt'), 0.001)
    clock = num(m.get('tinit')) + dt * num(m.get('init-step'))
    time = dt * num(m.get('nsteps'))
    for c in range(1, int(num(m.get('pull-ncoords'), 1)) + 1):
        own = lambda key, d='': m.get('pull-coord%d-%s' % (c, key), d)
        geometry = own('geometry', 'distance').lower()
        pair = own('groups').split()
        if geometry not in ('distance', 'direction') or len(pair) != 2:
            continue
        dims = [k for k, d in enumerate(own('dim', 'Y Y Y').split()[:3]) if d.lower().startswith('y')]
        sides = [math.sqrt(sum(x * x for x in gro.box[k])) for k in dims]
        if not sides or min(sides) <= 0:
            continue
        far = 0.49 * min(sides)
        begin, now, rate = num(own('init', '0')), None, num(own('rate', '0'))
        measured = own('start', 'no').lower() == 'yes'
        atoms = [(groups or {}).get(m.get('pull-group%s-name' % g, '').lower()) for g in pair]
        if all(atoms):
            d = [centre(gro, atoms[1])[k] - centre(gro, atoms[0])[k] for k in range(3)]
            for k in (2, 1, 0):
                turns = round(d[k] / gro.box[k][k]) if gro.box[k][k] else 0
                d = [x - turns * v for x, v in zip(d, gro.box[k])]
            if geometry == 'distance':
                now = math.sqrt(sum(d[k] ** 2 for k in dims))
            else:
                vec = values(own('vec', '0 0 0'))
                long = math.sqrt(sum(v * v for v in vec)) or 1
                now = sum(d[k] * vec[k] / long for k in dims) if len(vec) == 3 else None
        if measured:
            begin += now or 0
        begin += rate * clock
        end = begin + rate * time
        # A pull that goes on with an earlier one keeps its spring, which is rightly
        # ahead by the force; a window (rate 0) is drawn to its distance on purpose.
        goes_on = not measured and clock > 0 and m.get('continuation', 'no').lower() == 'yes'
        if rate and now is not None and not goes_on and abs(begin - now) > 0.05:
            say.append(('The spring of the pull starts at %.2f nm, but the distance is %.2f nm now: the pull begins '
                        'with a force of about %.0f kJ/(mol nm). %s' % (
                            begin, now, abs(begin - now) * num(own('k', '0')),
                            'Start the clock of the run at 0: leave the initial time empty.' if clock else
                            'Start it at the present distance (pull-coord%d-start = yes, no init).' % c), False))
        if max(abs(begin), abs(end)) > far:
            if abs(end) > abs(begin):
                say.append(('The pull goes from %.2f to %.2f nm, but the distance cannot pass half the box '
                            '(%.2f nm): use a longer box, fewer steps or a lower rate.' % (begin, end, far), False))
            else:
                say.append(('The pull distance of %.2f nm is more than half the box (%.2f nm): use a longer box.'
                            % (begin, far), False))
    return say


def centre(gro, atoms):
    """Middle of a group that may lie across the wall: from its first atom outwards."""
    last, total = gro.xyz[atoms[0]], [0.0] * 3
    for i in atoms:
        d = [a - b for a, b in zip(gro.xyz[i], last)]
        for k in (2, 1, 0):
            turns = round(d[k] / gro.box[k][k]) if gro.box[k][k] else 0
            d = [x - turns * v for x, v in zip(d, gro.box[k])]
        last = [a + b for a, b in zip(last, d)]
        total = [t + x for t, x in zip(total, last)]
    return [t / len(atoms) for t in total]


def box_checks(m, gro):
    if m.get('pbc', 'xyz').lower() != 'xyz':
        return []
    room = gro.room()
    if room <= 0:
        return [('The starting structure has no box, and the run is periodic.', True)]
    longest = max(num(m.get('rcoulomb'), 1.0), num(m.get('rvdw'), 1.0))
    if longest >= room:
        return [('The cutoff (%g nm) is longer than half the shortest side of the box (%.2f nm): '
                 'use a shorter cutoff or a larger box.' % (longest, room), True)]
    return []


def widest_gap(gro, axis):
    """The widest empty stretch (nm) along a box axis, across the wall too."""
    edge = gro.box[axis][axis]
    at = sorted(p[axis] % edge for p in gro.xyz)
    return max([b - a for a, b in zip(at, at[1:])] + [at[0] + edge - at[-1]])


def slab_thickness(top_path):
    """The thickness (nm) of the slab Prepare wrote into the topology, None without one."""
    with open(top_path, encoding='latin-1') as f:
        for line in f:
            found = re.match(r'; ECCE-SLAB thickness ([\d.]+) ', line)
            if found:
                return float(found.group(1))
    return None


def slab_checks(m, gro, thick=None):
    """A slab: a vacuum along z.  thick is what Prepare stored; without it, a slab
    fills x and y and has a gap of 2 nm or more along z."""
    if m.get('pbc', 'xyz').lower() != 'xyz' or not gro.xyz or min(gro.box[k][k] for k in range(3)) <= 0:
        return []
    if thick:
        # 0.05: the thickness is shown with one decimal
        gap, enough = gro.box[2][2] - thick, 2 * thick - 0.05
        if gap <= 0:                    # closed by an earlier run
            return []
    else:
        gap = widest_gap(gro, 2)
        if gap < 2 or max(widest_gap(gro, 0), widest_gap(gro, 1)) > 0.8:
            return []
        thick = gro.box[2][2] - gap
        enough = 1.8 * thick            # the gap is measured between atoms
    say = []
    running = (m.get('integrator') or 'md').lower() in RUNS
    soft = values(m.get('compressibility')) or [4.5e-5]
    fixed = m.get('pcoupltype', 'isotropic').lower() in ('semiisotropic', 'surface-tension') and soft[-1] == 0
    if running and m.get('pcoupl', 'no').lower() != 'no' and not fixed:
        say.append(('The system is a slab with %.1f nm of vacuum along z, and constant pressure closes the vacuum: '
                    'turn the pressure coupling off.' % gap, False))
    if m.get('dispcorr', 'no').lower() != 'no':
        say.append(('The dispersion correction assumes the same density everywhere, and this system is a slab with '
                    'vacuum: turn it off.', False))
    # grompp warns at 3dc without walls, so a wide vacuum is the advice
    if (m.get('coulombtype', '').lower().startswith('pme') and gap < enough and
            m.get('ewald-geometry', '3d').lower() == '3d'):
        say.append(('The slab feels the dipole of its copies above and below: a vacuum of at least twice the thickness '
                    'of the slab keeps that small (%.1f nm now, for a slab of %.1f nm).' % (gap, thick), False))
    return say


def system_checks(m, top, gro):
    say = []
    for name in dict.fromkeys(top.missing):
        if not OWN_FF.match(name):
            say.append(('The topology includes the file %s, which is not attached: attach it on the Inputs tab.'
                        % name, True))
    running = (m.get('integrator') or 'md').lower() in RUNS
    barostat = running and m.get('pcoupl', 'no').lower() != 'no'
    if top.restrained and barostat and m.get('refcoord-scaling', 'no').lower() == 'no':
        say.append(('Atoms are held in place while the pressure changes the box: '
                    'add the line refcoord-scaling = com on the Run settings tab.', True))
    if top.missing and say:
        return say
    # O-H and H-H of the rigid OPC water in min.ff before ECCE 9.8.
    if any(mol.get('settles') == [0.08724, 0.142461] for mol in top.molecules.values()):
        say.append(('The rigid OPC water has an H-H distance of 0.142461 nm (an H-O-H angle of 109.47 degrees); the '
                    'model has 0.13712 nm (103.6 degrees). Prepare the system again, or change the number under '
                    '[ settles ] in opc.itp, and repeat runs made with it.', False))
    atoms, charge = size_and_charge(top, gro)
    if atoms is not None and atoms != len(gro.xyz):
        return say + [('The topology has %d atoms and the starting structure %d: they are not of the same system.'
                       % (atoms, len(gro.xyz)), True)]
    if charge is not None and abs(charge) > 0.01 and m.get('coulombtype', '').lower().startswith('pme'):
        say.append(('The system has a net charge of %+.3g e, and PME needs a neutral one: add ions in GROMACS '
                    'Prepare.' % charge, True))
    if running:
        constraints = m.get('constraints', 'none').lower()
        light = any(count and not mol['rigid'] and any(
            (a[2] if a[2] else (1 if a[0].upper().startswith('H') else 12)) < 2 for a in mol['atoms']) and mol['bonds']
            for name, count in top.content for mol in [top.molecules.get(name)] if mol)
        most = 0.001 if constraints == 'none' else 0.0025
        if light and num(m.get('dt'), 0.001) > most * 1.001:
            say.append(('A time step of %g ps is too long for bonds to hydrogen: use at most %g ps%s.' % (
                num(m.get('dt')), 0.001 if constraints == 'none' else 0.002,
                ', or constrain those bonds' if constraints == 'none' else ''), False))
    if atoms is None:
        return say
    periodic = m.get('periodic-molecules', 'no').lower() == 'yes'
    through = endless(top, gro)
    if through and not periodic:
        say.append(('A molecule is bonded to itself through the wall of the box: '
                    'tick Periodic molecules on the Interaction tab.', False))
    if through is False and periodic:
        say.append(('Periodic molecules is ticked, but no molecule goes through the wall of the box: '
                    'take the tick off (it is for minerals and endless chains).', False))
    soft = max(values(m.get('compressibility')) or [4.5e-5])
    if barostat and through is False and soft < 1e-5:
        say.append(('The compressibility (%g per bar) is that of a mineral, so the box will hardly reach the right '
                    'density: use 4.5e-5 per bar for a liquid or a protein in water.' % soft, False))
    if barostat and periodic and through is not False and soft > 1e-5:
        say.append(('The compressibility (%g per bar) is that of water, and a mineral can then swing until the run '
                    'stops: use 2e-6 per bar.' % soft, False))
    return say


def force_field_checks(m, top_path):
    """Settings the force field was made with: its ; ECCE-RUN lines in the topology, or our table."""
    with open(top_path, encoding='latin-1') as f:
        text = f.read()
    listed = gmx_run_lines.cutoff_differs(m, text)
    if listed:
        source, say = listed
    else:
        source, other = gmx_run_lines.differences(m, text)
        say = ['%s is usually %s, this run has %s' % (n, wanted, has or 'none') for n, has, wanted in other]
    if not say:
        return []
    return [('%s: %s. The run can start, but density, structure and binding may differ from those of the '
             'force field.' % (source or 'The force field of this topology', '; '.join(say)), False)]


def check(work, mdp, index=''):
    """Everything about a run whose files lie in work, under their folders."""
    path = lambda name: os.path.join(work, name)
    m = read_mdp(path(mdp))
    say = mdp_checks(m)
    try:
        gro = Gro(path('conf.gro'))
        gro.xyz[0], gro.room()
    except (OSError, ValueError, IndexError):
        return say + [('The starting structure cannot be read: is it a complete .gro file?', True)]
    try:
        groups = read_ndx(path(index)) if index else None
    except (OSError, ValueError):
        groups = None
    if (m.get('integrator') or 'md').lower() in RUNS and not gro.moving and \
            m.get('continuation', 'no').lower() == 'yes' and m.get('gen-vel', 'no').lower() != 'yes':
        say.append(('The run continues an earlier one, but its starting structure has no velocities: run the '
                    'earlier dynamics task first, or start with new velocities.', False))
    try:
        thick = slab_thickness(path('topol.top'))
    except OSError:
        thick = None
    say += box_checks(m, gro) + slab_checks(m, gro, thick) + group_checks(m, groups, gro) + pull_checks(m, groups, gro)
    try:
        say += force_field_checks(m, path('topol.top'))
    except OSError:
        pass
    try:
        say += system_checks(m, Top(path('topol.top'), gmx_beads.mdp_defines(path(mdp))), gro)
    except (OSError, ValueError, IndexError):
        pass                            # a macro or a layout only grompp reads
    return say


def own_cell(pdb):
    """The structure's cell as three vectors in nm, None without one."""
    from gmx_protein import vectors
    with open(pdb, 'rb') as f:
        for line in f:
            if line.startswith(b'CRYST1'):
                v = vectors(line)
                return [[v[0] / 10, 0, 0], [v[1] / 10, v[2] / 10, 0], [x / 10 for x in v[3:6]]] if v else None
    return None


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def cell_size(cell):
    """(volume, the smallest distance between two opposite faces)"""
    volume = abs(sum(p * q for p, q in zip(cell[0], cross(cell[1], cell[2]))))
    faces = [cross(cell[(k + 1) % 3], cell[(k + 2) % 3]) for k in range(3)]
    return volume, min(volume / math.sqrt(sum(x * x for x in f)) for f in faces)


def image_distance(xyz, cell, cutoff):
    """The smallest distance between the solute and its copies in the next cells, None above the cutoff."""
    grid = {}
    for r in xyz:
        grid.setdefault(tuple(int(math.floor(x / cutoff)) for x in r), []).append(r)
    low = [min(r[k] for r in xyz) - cutoff for k in range(3)]
    high = [max(r[k] for r in xyz) + cutoff for k in range(3)]
    best = None
    ways = [(i, j, k) for i in (-1, 0, 1) for j in (-1, 0, 1) for k in (-1, 0, 1)]
    for way in ways[14:]:               # the others are the same pairs again
        shift = [sum(n * v[k] for n, v in zip(way, cell)) for k in range(3)]
        for r in xyz:
            p = [r[k] + shift[k] for k in range(3)]
            if any(p[k] < low[k] or p[k] > high[k] for k in range(3)):
                continue
            at = [int(math.floor(x / cutoff)) for x in p]
            for w in ways:
                for q in grid.get((at[0] + w[0], at[1] + w[1], at[2] + w[2]), ()):
                    d = sum((a - b) ** 2 for a, b in zip(p, q))
                    if d < cutoff * cutoff and (best is None or d < best):
                        best = d
    return None if best is None else math.sqrt(best)


def cell_checks(xyz, cell):
    """The structure's own cell as the box: is there one, and is it large enough?"""
    if not cell:
        return [('The box is to be the structure\'s own cell, but the structure has none: give it a cell in the '
                 'Builder, or choose a box type with a distance to the edge.', True)]
    near = image_distance(xyz, cell, 1.0) if xyz else None
    return [] if near is None else [
        ('The cell of the structure is small: the molecule comes within %.2f nm of its own copy in the next cell, '
         'closer than the cutoff of 1 nm, so it feels itself. Make the cell larger in the Builder, or choose a box '
         'type with a distance to the edge.' % near, False)]


def prepare(recipe, pdb=''):
    """A Prepare recipe: a protein in a box of water."""
    say, xyz, solute = [], [], []
    if pdb:
        with open(pdb, encoding='latin-1') as f:
            for line in f:
                if line.startswith(('ATOM', 'HETATM')):
                    try:
                        xyz.append([float(line[30 + 8 * k:38 + 8 * k]) / 10 for k in range(3)])
                        if line[17:21].strip().upper() not in WATER:
                            solute.append(xyz[-1])
                    except ValueError:
                        pass
                elif line.startswith('ENDMDL'):
                    break
        if not xyz:
            return [('The structure file has no atoms that can be read.', True)]
    span = [max(r[k] for r in xyz) - min(r[k] for r in xyz) for k in range(3)] if xyz else [0, 0, 0]
    size = values(recipe.get('SIZE'))
    if len(size) == 3:
        over = ['xyz'[k] for k in range(3) if span[k] > size[k]]
        if over:
            say.append(('The structure is longer than the box along %s: make the box larger.' % ', '.join(over), False))
        shortest = min(size)
    elif recipe.get('BOX') == 'cell':
        cell = own_cell(pdb) if pdb else None
        say += cell_checks(solute, cell) if pdb else []
        shortest = cell_size(cell)[1] if cell else 0
    else:
        # Every box but a triclinic one is as wide as the longest side needs.
        side = min if recipe.get('BOX') == 'triclinic' else max
        shortest = side(span) + 2 * num(recipe.get('DIST'), 1.0) if xyz else 0
    if 0 < shortest <= 2.0:
        say.append(('The box is only %.2f nm at its shortest, and adding ions needs more than 2 nm (twice the '
                    'cutoff of 1 nm).' % shortest, True))
    return say


def extent(xyz):
    """(longest distance between two atoms, edges along x, y, z), nm.  The longest distance is
    looked for among the outermost atoms along many directions: all pairs take too long here."""
    edges = [max(r[k] for r in xyz) - min(r[k] for r in xyz) for k in range(3)]
    outer = set()
    for i in range(200):
        z = 1 - (i + 0.5) / 100
        r, a = math.sqrt(1 - z * z), i * 2.399963
        way = (r * math.cos(a), r * math.sin(a), z)
        outer.add(max(range(len(xyz)), key=lambda n: sum(p * q for p, q in zip(xyz[n], way))))
    outer = [xyz[n] for n in outer]
    return math.sqrt(max(sum((a - b) ** 2 for a, b in zip(p, q)) for p in outer for q in outer)), edges


def prepare_size(recipe, pdb):
    """What a protein Prepare will give, about: the machine and the time to ask for depend on
    it, and pdb2gmx, editconf, solvate and genion may be on another computer only."""
    xyz, charge, waters, seen = [], 0, 0, set()
    with open(pdb, encoding='latin-1') as f:
        for line in f:
            if line.startswith('ENDMDL'):
                break
            name, res = line[12:16].strip(), line[17:21].strip().upper()
            if not line.startswith(('ATOM', 'HETATM')) or line[16] not in ' A1' or name.lstrip('0123456789')[:1] in 'HD':
                continue
            if res in WATER:
                waters += name[:1] == 'O'
                continue
            try:
                xyz.append([float(line[30 + 8 * k:38 + 8 * k]) / 10 for k in range(3)])
            except ValueError:
                return ''
            if name == 'P':
                charge -= 1
            if line[21:27] not in seen:
                seen.add(line[21:27])
                charge += IONS.get(res, 0) + (res in ('ARG', 'LYS', 'LYSH', 'HIP', 'HISH', 'HSP')) - (res in ('ASP', 'GLU'))
    size, dist, kind = values(recipe.get('SIZE')), num(recipe.get('DIST'), 1.0), recipe.get('BOX', 'dodecahedron')
    if len(xyz) < 10 or waters > len(xyz) / 2:      # solvated already: the job keeps that box
        return ''
    cell = own_cell(pdb) if kind == 'cell' and len(size) != 3 else None
    if kind == 'cell' and len(size) != 3 and not cell:
        return ''
    if cell:
        edge, volume = ' x '.join('%.3g' % math.sqrt(sum(x * x for x in v)) for v in cell), cell_size(cell)[0]
        kind = "the structure's own cell"
    elif len(size) == 3:
        edge, volume = ' x '.join('%.3g' % s for s in size), size[0] * size[1] * size[2]
    else:
        longest, edges = extent(xyz)
        longest, edges = longest + 0.1, [e + 0.12 for e in edges]       # the hydrogens outside
        edges = [e + 2 * dist for e in edges] if kind == 'triclinic' else [longest + 2 * dist]
        edge = ' x '.join('%.1f' % e for e in edges)
        volume = {'triclinic': edges[0] * edges[-1] * edges[len(edges) // 2], 'cubic': edges[0] ** 3,
                  'octahedron': 0.7698 * edges[0] ** 3}.get(kind, 0.7071 * edges[0] ** 3)
    water = max(0, 32.8 * (volume - 0.0185 * len(xyz)))
    ions = round(num(recipe.get('CONC')) * volume * 0.6022)
    neutral = recipe.get('NEUT', '1') != '0'
    plus = ions + (max(0, -charge) if neutral else 0)
    minus = ions + (max(0, charge) if neutral else 0)
    water = max(0, water - plus - minus)
    sites = 5 if recipe.get('WATER', '').startswith('tip5p') else \
        4 if recipe.get('WATER', '').startswith(('tip4p', 'opc')) and recipe.get('WATER') != 'opc3' else 3

    def about(n):
        return '%d' % (round(n, 2 - len('%d' % n)) if n >= 100 else n)
    return ('About what the job will make: a box of %s nm (%s) with %s water molecules, %d positive and %d negative '
            'ions, %s atoms in all. The charge of the protein is about %+d e before the ions, with every histidine '
            'neutral.' % (edge, kind if len(size) != 3 else 'rectangular', about(water), plus, minus,
                          about(sites * water + 2 * len(xyz) + plus + minus), charge))
