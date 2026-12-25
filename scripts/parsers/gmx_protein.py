"""What GROMACS Prepare settles in a protein's file before pdb2gmx sees it,
shared by gromacs.launchpp and gensub.

pdb2gmx joins every residue to the next one of its chain, however far apart
they are.  A TER line ends the chain at a gap; a chain cut by the wall of its
cell is put together instead.  With -ignh it also forgets which residues the
file's hydrogens protonate, so those get the name of that state.  Where a
residue lies in several places it could mix them, so one place is chosen for the
whole residue.  Everything done is said; nothing stops.  The job may have no python3, so awk_program()
says the same: change both.
"""
import math
import re

CAPS = ['NH2', 'NME', 'NAC', 'CT3', 'NMA']      # after the last residue; ACE before the first
BOND = 2.5          # Angstrom; pdb2gmx calls a longer bond a "Long Bond"
LINK = 2.0          # Angstrom; no bond between C, N, O and P is longer
ANCHORS = ['SG', 'NZ', 'OG', 'OG1', 'OH', 'ND1', 'ND2', 'NE2', 'OD1', 'OD2', 'OE1', 'OE2']     # may hold a ligand
WATERS = ['HOH', 'WAT', 'SOL', 'TIP', 'DOD', 'H2O']
CROWD = 20          # a molecule with more copies is no ligand
SPREAD = 10.0       # no atom of a residue is farther from its CA
STATES = {'HISH': 'protonated, charge +1', 'HISD': 'its hydrogen on ND1', 'HISE': 'its hydrogen on NE2',
          'ASPH': 'protonated, no charge', 'GLUH': 'protonated, no charge', 'LYSN': 'one hydrogen less, no charge',
          'CYM': 'without its hydrogen, charge -1'}
# Every force field of a family takes the names above but these; '' is none.
# '-': pdb2gmx takes it only as an answer to its -asp and -glu menus, which ECCE does not give.
OWN_NAMES = [('^amber', {'ASPH': 'ASH', 'GLUH': 'GLH'}), ('^charmm', {'ASPH': 'ASPP', 'GLUH': 'GLUP', 'CYM': ''}),
             ('^(oplsaa|gromos)', {'ASPH': '-', 'GLUH': '-', 'CYM': ''})]
NO_END = ['ASH', 'GLH', 'LYSN', 'CYM']          # AMBER has these only inside a chain
MENU = ('ECCE cannot set that with {}: it gets its usual state, charge -1. '
        'With an AMBER or CHARMM force field the state is kept.')
ADVICE = ('GROMACS would join them with a bond. ECCE ends the chain there: both ends are free and charged. '
          'Build the missing part first if the gap is near what you study.')
STRAND = ('GROMACS would join them with a bond. ECCE ends the strand there and leaves out the phosphate after the gap, '
          'as at the start of any strand. Build the missing part if the gap is near what you study.')
LINKED = ('so it gets its usual state. pdb2gmx makes such a bond only when the force field knows it: '
          'look for it in the topology.')
WALL = 'are bridged through the wall of the cell; pdb2gmx does not make that bond.'
METALS = ['ZN', 'FE', 'CU', 'NI', 'CO', 'MN', 'CD']
HOLDS = 3.0         # Angstrom from such a metal to the S or N that holds it
LISTED = 6          # residues named in one line
MODELS = ('The file has {} models; only the first is used. The models of an NMR structure are versions of one '
          'molecule, those of a biological assembly are its parts and belong together.')
BRIDGE = ('but their chains stay separate molecules, and pdb2gmx makes no bond between those. '
          'Choose "Merge chains into one molecule" to keep the bridge.')
METAL = ('pdb2gmx does not look at metals: it makes no bond to them and gives a Cys or His its usual hydrogen. '
         'A Cys at a metal has usually lost its hydrogen, and a His has it on the other nitrogen. '
         'Hydrogens in the file decide both (a Cys without one: with AMBER only).')


def distance(p, q):
    """math.dist came with Python 3.8; a compute machine may have 3.6."""
    return math.sqrt(sum((a - b) ** 2 for a, b in zip(p, q)))


def vectors(line):
    """The cell of a CRYST1 line, None when it is no real cell."""
    try:
        a, b, c, al, be, ga = [float(line[i:j]) for i, j in ((6, 15), (15, 24), (24, 33), (33, 40), (40, 47), (47, 54))]
    except ValueError:
        return None
    if min(a, b, c) < 3 or min(al, be, ga) <= 0:
        return None
    ca, cb, cg = [math.cos(x * math.pi / 180) for x in (al, be, ga)]
    sg = math.sin(ga * math.pi / 180)
    cy = (ca - cb * cg) / sg
    return a, b * cg, b * sg, c * cb, c * cy, c * math.sqrt(max(1 - cb * cb - cy * cy, 1e-6)), min(a, b, c)


def own_names(ff):
    return next((names for pattern, names in OWN_NAMES if re.search(pattern, ff)), None)


def is_hydrogen(line):
    """By the element; by the atom's name where the file gives none (HG may be mercury)."""
    element = line[76:78].strip().upper()
    return (element if element.isalpha() else line[12:16].strip().lstrip(b'0123456789')[:1]) in (b'H', b'D')


def holder(name, heavy):
    """The heavy atom of the names given that hydrogen `name` is on, going by its name."""
    if name[:1].isdigit():
        name = name[1:] + name[:1]
    fit = [a for a in heavy if len(a) > 1 and name[1:].startswith(a[1:])]
    return max(fit, key=len) if fit else None


def one_place(lines):
    """The lines of the first model with one alternate location of each residue:
    the first that has every heavy atom the others have.  Where none has, the
    first, with what it lacks from the others.  Also notes and warnings."""
    notes, warnings, first, groups, last, part = [], [], [], [], None, 0
    models = sum(line.startswith(b'MODEL') for line in lines)
    for line in lines:
        first.append(line)
        if models > 1 and line.startswith(b'ENDMDL'):
            first.append(b'')
            break
    if models > 1:
        warnings.append(MODELS.format(models))
    for i, line in enumerate(first):
        if line.startswith((b'TER', b'END')):
            part += 1
        elif line.startswith((b'ATOM  ', b'HETATM')):
            if last != (part, line[21:27]):     # two kinds of residue can share a number
                last = (part, line[21:27])
                groups.append([])
            groups[-1].append(i)
    drop, blank, used, mixed = set(), set(), {}, []
    for group in groups:
        have, every = {}, []
        for i in group:
            c, name = first[i][16:17], first[i][12:16].strip()
            if c.strip():
                atoms = have.setdefault(c, [])
                if not is_hydrogen(first[i]):
                    atoms.append((first[i][17:20], name))
                    if atoms[-1] not in every:
                        every.append(atoms[-1])
        if len(have) < 2:
            continue
        whole = [c for c in have if set(have[c]) == set(every)]
        pick = whole[0] if whole else next(iter(have))
        kinds = [first[i][17:20] for i in group if first[i][16:17] == pick]
        lacks = [a for a in every if a not in have[pick] and a[0] in kinds]
        lent = {}       # the hydrogens come with the atom they are on
        for i in group:
            atom = (first[i][17:20], first[i][12:16].strip())
            if first[i][16:17].strip() and atom in lacks:
                lent.setdefault(atom, first[i][16:17])
        for i in group:
            c, atom = first[i][16:17], (first[i][17:20], first[i][12:16].strip())
            if not c.strip():
                if first[i][17:20] not in kinds:    # shared by two kinds of residue
                    first[i] = first[i][:17] + kinds[0] + first[i][20:]
                continue
            if c != pick and is_hydrogen(first[i]):
                on = holder(atom[1], [a[1] for a in every if a[0] == atom[0]])
                if lent.get((atom[0], on)) != c:
                    drop.add(i)
                    continue
            elif c != pick:
                if atom not in lacks:
                    drop.add(i)
                    continue
                lacks.remove(atom)
            blank.add(i)
        line = first[group[0]]
        who = '{} {}{}'.format(kinds[0].decode('latin-1').strip(), line[22:27].decode('latin-1').strip(),
                               ' chain ' + line[21:22].decode('latin-1') if line[21:22].strip() else '')
        used.setdefault(pick.decode('latin-1'), []).append(who)
        if any(a not in have[pick] and a[0] in kinds for a in every):
            mixed.append(who)

    def some(names):
        return ', '.join(names[:LISTED]) + (' and {} more'.format(len(names) - LISTED) if len(names) > LISTED else '')
    for c in used:
        notes.append('alternate locations: {} is used, the others are left out, in {}'.format(c, some(used[c])))
    if mixed:
        warnings.append('No alternate location is complete in {}: the atoms the first one lacks are taken from '
                        'another. Look at the bonds there.'.format(some(mixed)))
    return [line[:16] + b' ' + line[17:] if i in blank else line for i, line in enumerate(first) if i not in drop], \
        notes, warnings


def rewrite(text, ff, merge=True):
    """The PDB text for pdb2gmx, what was changed, and what the user should look at."""
    lines, notes, warnings = one_place(text.encode('utf-8', 'surrogateescape').split(b'\n'))
    keys, atoms, rows, part, cell = [], [], [], 0, None
    for i, line in enumerate(lines):
        if line.startswith((b'ATOM  ', b'HETATM')):
            key = (part, line[17:27])
            if not keys or keys[-1] != key:
                keys.append(key)
                atoms.append({})
                rows.append([])
            rows[-1].append(i)
            atoms[-1].setdefault(line[12:16].decode('latin-1').strip(), i)
        elif line.startswith((b'TER', b'END')):
            part += 1
        elif line.startswith(b'CRYST1') and not cell:
            cell = vectors(line.decode('latin-1'))
    for j, a in enumerate(atoms):       # CHARMM's names in the caps
        r = keys[j][1][:3].decode('latin-1')
        if r == 'ACE' and 'C' not in a and 'CY' in a:
            a['C'] = a['CY']
        if r in CAPS and 'N' not in a and 'NT' in a:
            a['N'] = a['NT']
    moved = {}

    def at(i):
        p = []
        for k in (30, 38, 46):
            try:
                p.append(float(lines[i][k:k + 8]))
            except ValueError:
                p.append(0.0)
        return [x + s for x, s in zip(p, moved.get(i, (0, 0, 0)))]

    def res(j):
        return keys[j][1][:3].decode('latin-1')

    def number(j):
        return keys[j][1][5:].decode('latin-1').strip()

    def chain(j):
        c = keys[j][1][4:5].decode('latin-1').strip()
        return ' of chain ' + c if c else ''

    def backbone(j):
        return {'N', 'CA', 'C'} <= set(atoms[j])

    def joined(j):
        if j < 0 or j + 1 >= len(keys) or keys[j][0] != keys[j + 1][0] or keys[j][1][4:5] != keys[j + 1][1][4:5]:
            return False
        return ((backbone(j) or (res(j) == 'ACE' and 'C' in atoms[j])) and
                (backbone(j + 1) or (res(j + 1) in CAPS and 'N' in atoms[j + 1])))

    def sugar(j, atom):
        """An atom of a nucleotide, None when residue j is none or lacks it."""
        a = atoms[j]
        if not (("C3'" in a and "C4'" in a) or ('C3*' in a and 'C4*' in a)):
            return None
        return a.get(atom + "'", a.get(atom + '*'))

    def link(j):
        """The two atoms that join residue j to the one before it, None when nothing does."""
        if joined(j - 1):
            return atoms[j - 1]['C'], atoms[j]['N']
        if j < 1 or keys[j][0] != keys[j - 1][0] or keys[j][1][4:5] != keys[j - 1][1][4:5]:
            return None
        one, two = sugar(j - 1, 'O3'), sugar(j, 'C3') and atoms[j].get('P', sugar(j, 'O5'))
        return (one, two) if one is not None and two is not None else None

    def shift(p, ref):
        """The whole cells that bring point p closest to ref."""
        if not cell:
            return 0, 0, 0
        ax, bx, by, cx, cy, cz = cell[:6]
        x, y, z = [q - r for q, r in zip(p, ref)]
        n3 = math.floor(z / cz + 0.5)
        y, x = y - n3 * cy, x - n3 * cx
        n2 = math.floor(y / by + 0.5)
        x -= n2 * bx
        n1 = math.floor(x / ax + 0.5)
        return -n1 * ax - n2 * bx - n3 * cx, -n2 * by - n3 * cy, -n3 * cz

    def apart(i, k):
        return distance(at(i), at(k))

    def gap(i, k):
        """The distance of two atoms, or of their nearest images."""
        p, ref = at(i), at(k)
        d = distance(p, ref)
        return min(d, distance([q + s for q, s in zip(p, shift(p, ref))], ref)) if cell and d > 1 else d

    def near(i, ref, limit):
        """Moves atom i by whole cells next to ref when only that brings it within the limit."""
        p = at(i)
        d = distance(p, ref)
        if d <= limit or not cell:
            return d
        s = shift(p, ref)
        if distance([q + t for q, t in zip(p, s)], ref) > limit:
            return d
        old = moved.get(i, (0, 0, 0))
        moved[i] = [q + t for q, t in zip(old, s)]
        return 0

    def gather(j, hub):
        """Puts residue j together round its atom hub; bond by bond in a cell not much larger than it."""
        placed, left = [hub], [i for i in rows[j] if i != hub]
        n = 0
        while cell and cell[6] < 2 * SPREAD and n < len(placed):
            p, n = placed[n], n + 1
            for i in list(left):
                limit = 1.4 if is_hydrogen(lines[i]) or is_hydrogen(lines[p]) else LINK
                if gap(i, p) < limit:
                    near(i, at(p), limit)
                    left.remove(i)
                    placed.append(i)
        for i in left:
            near(i, at(hub), SPREAD)

    def limit_of(i):
        return BOND if lines[i][12:16].strip().startswith(b'S') else LINK

    breaks, said, lost = {}, '', set()
    for j in range(len(keys)):
        ends = link(j)
        if not (backbone(j) or joined(j) or ends or sugar(j, 'C3') is not None):
            continue
        before = len(moved)
        if ends:
            try:
                gone = int(re.sub(r'\D+$', '', number(j))) - int(re.sub(r'\D+$', '', number(j - 1))) - 1
            except ValueError:
                gone = 0
            # where residues are missing, an image next door is another molecule
            d = apart(*ends) if gone > 0 else near(ends[1], at(ends[0]), BOND)
            if d > BOND:
                breaks[rows[j][0]] = 1
                strand = not joined(j - 1)
                if strand:
                    lost.update(i for a, i in atoms[j].items() if a in ('P', 'OP1', 'OP2', 'OP3', 'O1P', 'O2P', 'O3P'))
                pair = '{} {} and {} {}{}'.format(res(j - 1).strip(), number(j - 1), res(j).strip(), number(j), chain(j))
                warnings.append((('Between {}, {} residue{} missing ({:.2f} nm). '.format(
                    pair, gone, ' is' if gone == 1 else 's are', d / 10) if gone > 0 else
                    '{} follow each other in the file but are {:.2f} nm apart. '.format(pair, d / 10))) + (STRAND if strand else ADVICE))
        if backbone(j):
            near(atoms[j]['CA'], at(atoms[j]['N']), BOND)
        gather(j, atoms[j]['CA'] if backbone(j) else atoms[j].get('N', rows[j][0]) if joined(j) or joined(j - 1) else
               ends[1] if ends else sugar(j, 'C3'))
        if len(moved) > before and said != keys[j][1][4:5] + b'%d' % keys[j][0]:
            said = keys[j][1][4:5] + b'%d' % keys[j][0]
            notes.append('{} is cut by the wall of its cell; it is put together from {} {} on'.format(
                chain(j)[4:] or 'the chain', res(j).strip(), number(j)))

    # a ligand bonded to a chain goes where the chain went
    kinds = [res(j) for j in range(len(keys))]
    loose = [j for j in range(len(keys)) if cell and len(rows[j]) > 1 and not backbone(j) and not joined(j) and
             not joined(j - 1) and sugar(j, 'C3') is None and kinds[j] not in WATERS and kinds.count(kinds[j]) <= CROWD]
    fresh = [i for j in range(len(keys)) if backbone(j) for i in rows[j]
             if loose and lines[i][12:16].decode('latin-1').strip() in ANCHORS]
    while fresh and loose:
        reached = []
        for j in list(loose):
            hit = next(((i, k) for i in rows[j] if not is_hydrogen(lines[i]) for k in fresh
                        if gap(i, k) < limit_of(k)), None)
            if hit:
                before = len(moved)
                near(hit[0], at(hit[1]), limit_of(hit[1]))
                gather(j, hit[0])
                if len(moved) > before:
                    notes.append('{} {}{} goes to the chain it is bonded to'.format(
                        res(j).strip(), number(j), chain(j).replace(' of', '')))
                loose.remove(j)
                reached += [i for i in rows[j] if not is_hydrogen(lines[i])]
        fresh = reached

    # what a side chain may be bonded to besides a Cys
    guests = [(k, i) for k in range(len(keys)) if not backbone(k) and kinds[k] not in WATERS for i in rows[k]
              if not is_hydrogen(lines[i]) and
              lines[i][12:16].decode('latin-1').strip().rstrip('0123456789') not in METALS]
    linked = []

    def bonded(j, atom):
        """Whether that atom of residue j is bonded to something that is no part of its chain."""
        i = atoms[j].get(atom)
        for k, g in guests if i is not None else []:
            d = gap(g, i)
            if k != j and d < limit_of(i):
                linked.append('{} is bonded to {} ({:.2f} nm), {}'.format(who(j), who(k), d / 10, LINKED))
                return True
        return False

    def tied(j, k, atom):
        """A residue without N, CA and C goes on with the chain at that atom of residue j."""
        return (0 <= k < len(keys) and keys[j][0] == keys[k][0] and keys[j][1][4:5] == keys[k][1][4:5] and
                not backbone(k) and kinds[k] not in WATERS and any(gap(i, atoms[j][atom]) < LINK for i in rows[k]))

    def has(j, *names):
        return any(n in atoms[j] or n[-1:] + n[:-1] in atoms[j] for n in names)

    def state(j):
        """The state the hydrogens (or the name) in the file give residue j, '' for the usual one."""
        r = keys[j][1][:4].decode('latin-1').strip()
        if r == 'HIS':
            return {(1, 1): 'HISH', (1, 0): 'HISD', (0, 1): 'HISE'}.get((+has(j, 'HD1'), +has(j, 'HE2')), '')
        if r == 'ASPH' or (r == 'ASP' and has(j, 'HD1', 'HD2')):
            return 'ASPH'
        if r == 'GLUH' or (r == 'GLU' and has(j, 'HE1', 'HE2')):
            return 'GLUH'
        if r == 'LYS' and has(j, 'HZ1') + has(j, 'HZ2') + has(j, 'HZ3') == 2 and not bonded(j, 'NZ'):
            return 'LYSN'
        if r == 'CYS' and turning and has(j, 'HB1', 'HB2', 'HB3') and not has(j, 'HG', 'HG1') and 'SG' in atoms[j]:
            if not any(k != j and gap(atoms[j]['SG'], atoms[k]['SG']) < BOND
                       for k in range(len(keys)) if res(k) in ('CYS', 'CYX') and 'SG' in atoms[k]) and \
                    not bonded(j, 'SG'):
                return 'CYM'
        return ''

    # a file from X-rays may lack only the hydrogens that can turn: then a Cys without HG says nothing
    turning = any((res(j) in ('SER', 'CYS') and has(j, 'HG', 'HG1')) or (res(j) == 'THR' and has(j, 'HG1')) or
                  (res(j) == 'TYR' and has(j, 'HH')) for j in range(len(keys)))

    def who(j):
        return '{} {}{}'.format(res(j).strip(), number(j), chain(j).replace(' of', ''))

    def usual(j):
        if keys[j][1][:4] in (b'ASPH', b'GLUH'):    # or it would still get an answer in a menu
            names.update((i, keys[j][1][:3] + b' ') for i in rows[j])

    own, names, settled = own_names(ff), {}, set()
    for j in range(len(keys)):
        s = state(j) if backbone(j) else ''
        if not s:
            continue
        inside = [joined(k) and rows[k + 1][0] not in breaks for k in (j - 1, j)]
        inside = [inside[0] or tied(j, j - 1, 'N'), inside[1] or tied(j, j + 1, 'C')]
        name = '' if own is None else own.get(s, s)
        what = '{}: {}'.format(who(j), STATES[s])
        if name == '-':
            warnings.append('{} in the file. {}'.format(what, MENU.format(ff)))
            usual(j)
            continue
        if not name or (name in NO_END and ff.startswith('amber') and not all(inside)):
            warnings.append('{} in the file. {} has no such residue{}: it gets its usual state.'.format(
                what, ff, ' at a chain end' if name else ''))
            usual(j)
            continue
        settled.add(j)
        notes.append('{}, as in the file (called {})'.format(what, name))
        for i in rows[j]:
            names[i] = name.ljust(4).encode('ascii')

    warnings += linked
    unit, sulfur = [], []
    for j in range(len(keys)):
        same = j and keys[j][0] == keys[j - 1][0] and keys[j][1][4:5] == keys[j - 1][1][4:5] and rows[j][0] not in breaks
        unit.append(unit[-1] if same else j)
        if res(j) in ('CYS', 'CYX') and 'SG' in atoms[j]:
            sulfur.append(j)
    for n, j in enumerate(sulfur):
        for k in sulfur[n + 1:]:
            d = apart(atoms[j]['SG'], atoms[k]['SG'])
            if d < BOND and not merge and unit[j] != unit[k]:
                warnings.append('{} and {} are bridged ({:.2f} nm), {}'.format(who(j), who(k), d / 10, BRIDGE))
            elif d >= BOND and cell and gap(atoms[j]['SG'], atoms[k]['SG']) < BOND:
                warnings.append('{} and {} {}'.format(who(j), who(k), WALL))
    for j in range(len(keys)):
        if len(rows[j]) != 1 or not set(atoms[j]) & set(METALS):
            continue
        metal = list(atoms[j])[0]
        holds = [who(k) for k in range(len(keys)) if k not in settled and
                 any(a in atoms[k] and apart(atoms[k][a], atoms[j][metal]) < HOLDS
                     for a in {'CYS': ['SG'], 'HIS': ['ND1', 'NE2']}.get(res(k), []))]
        if holds:
            warnings.append('{} is held by {}. {}'.format(who(j), ', '.join(holds), METAL))
    out = []
    for i, line in enumerate(lines):
        if i in breaks:
            out.append(b'TER')
        if i in lost:
            continue
        if i in moved:
            line = line[:30] + ''.join('%8.3f' % x for x in at(i)).encode('ascii') + line[54:]
        if i in names:
            line = line[:17] + names[i] + line[21:]
        out.append(line)
    return b'\n'.join(out).decode('utf-8', 'surrogateescape'), notes, warnings


def long_bonds(out):
    """What pdb2gmx's own output says of bonds no molecule has."""
    found = set(re.findall(r'Long Bond \((\d+-\d+ = [0-9.]+) nm\)', out))
    if not found:
        return []
    return ['pdb2gmx made bonds that are far too long: {}, the longest {:.2f} nm. Atoms are missing or in the '
            'wrong place there; the output names them after "Long Bond".'.format(
                len(found), max(float(f.split('= ')[1]) for f in found))]


def awk_program():
    """Run as `awk -v ff=NAME -v merge=1 -f x.awk in.pdb`, or with part=long on pdb2gmx's
    output; what there is to say goes to stderr."""
    setup = '  split("{}", w, " "); for (i in w) iscap[w[i]] = 1\n'.format(' '.join(CAPS))
    setup += '  BOND = {}; SPREAD = {}\n  ADVICE = "{}"\n  MENU = "{}"\n'.format(
        BOND, SPREAD, ADVICE, MENU.replace('{}', '%s'))
    for var, words in (('anchor', ANCHORS), ('iswater', WATERS), ('phosphate', ['P', 'OP1', 'OP2', 'OP3', 'O1P', 'O2P', 'O3P'])):
        setup += '  split("{}", w, " "); for (i in w) {}[w[i]] = 1\n'.format(' '.join(words), var)
    setup += '  LINK = {}; CROWD = {}\n'.format(LINK, CROWD)
    setup += ''.join('  {} = "{}"\n'.format(*s) for s in (('STRAND', STRAND), ('LINKED', LINKED), ('WALL', WALL)))
    setup += ''.join('  told["{}"] = "{}"\n'.format(*s) for s in sorted(STATES.items()))
    setup += '  split("{}", w, " "); for (i in w) noend[w[i]] = 1\n'.format(' '.join(NO_END))
    setup += '  split("{}", w, " "); for (i in w) ismetal[w[i]] = 1\n'.format(' '.join(METALS))
    setup += '  HOLDS = {}; LISTED = {}\n'.format(HOLDS, LISTED)
    setup += ''.join('  {} = "{}"\n'.format(name, text.replace('"', '\\"')) for name, text in (
        ('MODELS', MODELS.replace('{}', '%d')), ('BRIDGE', BRIDGE), ('METAL', METAL)))
    for pattern, names in OWN_NAMES:
        setup += '  if (!family && ff ~ /{}/) {{ family = 1; {} }}\n'.format(
            pattern, '; '.join('own["{}"] = "{}"'.format(*n) for n in sorted(names.items())))
    return r"""function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s }
function floor(x,  n) { n = int(x); return n > x ? n - 1 : n }
function note(s) { print "ECCE-PREPARE " s > "/dev/stderr" }
function warn(s) { note("WARNING: " s) }
function vectors(l,  a, b, c, ca, cb, cg, sg, r) {
  a = substr(l, 7, 9) + 0; b = substr(l, 16, 9) + 0; c = substr(l, 25, 9) + 0
  ca = substr(l, 34, 7) + 0; cb = substr(l, 41, 7) + 0; cg = substr(l, 48, 7) + 0
  if (a < 3 || b < 3 || c < 3 || ca <= 0 || cb <= 0 || cg <= 0) return
  r = atan2(0, -1) / 180; sg = sin(cg * r); ca = cos(ca * r); cb = cos(cb * r); cg = cos(cg * r)
  small = a < b ? a : b; if (c < small) small = c
  ax = a; bx = b * cg; by = b * sg; cx = c * cb; r = (ca - cb * cg) / sg; cy = c * r
  r = 1 - cb * cb - r * r; cz = c * sqrt(r > 1e-6 ? r : 1e-6)
}
function res(j) { return substr(id[j], 1, 3) }
function num(j) { return trim(substr(id[j], 6)) }
function chain(j,  c) { c = trim(substr(id[j], 5, 1)); return c == "" ? "" : " chain " c }
function backbone(j) { return ((j, "N") in has) && ((j, "CA") in has) && ((j, "C") in has) }
function joined(j) {
  if (j < 1 || j >= nr || part_of[j] != part_of[j + 1] || substr(id[j], 5, 1) != substr(id[j + 1], 5, 1)) return 0
  return (backbone(j) || (res(j) == "ACE" && ((j, "C") in has))) &&
         (backbone(j + 1) || ((res(j + 1) in iscap) && ((j + 1, "N") in has)))
}
function dist(x, y, z) { return sqrt(x * x + y * y + z * z) }
function hydrogen(l,  e) {
  e = toupper(trim(substr(l, 77, 2)))
  if (e !~ /^[A-Z]+$/) { e = trim(substr(l, 13, 4)); sub(/^[0-9]+/, "", e); e = substr(e, 1, 1) }
  return e == "H" || e == "D"
}
# The atom of nucleotide j, 0 when it is none or lacks it.
function sugar(j, a,  p) {
  p = (j, "C3\047") in has && (j, "C4\047") in has
  if (!p && !(((j, "C3*") in has) && ((j, "C4*") in has))) return 0
  return ((j, a "\047") in has) ? has[j, a "\047"] : ((j, a "*") in has) ? has[j, a "*"] : 0
}
# Sets e1 and e2, the atoms that join residue j to the one before it.
function link(j) {
  if (joined(j - 1)) { e1 = has[j - 1, "C"]; e2 = has[j, "N"]; return 1 }
  if (j < 2 || part_of[j] != part_of[j - 1] || substr(id[j], 5, 1) != substr(id[j - 1], 5, 1)) return 0
  e1 = sugar(j - 1, "O3"); e2 = sugar(j, "C3") ? (((j, "P") in has) ? has[j, "P"] : sugar(j, "O5")) : 0
  return e1 && e2
}
# Sets sx, sy, sz, the whole cells that bring atom i closest to atom r.
function shift(i, r,  x, y, z, n1, n2, n3) {
  x = X[i] - X[r]; y = Y[i] - Y[r]; z = Z[i] - Z[r]
  n3 = floor(z / cz + 0.5); n2 = floor((y - n3 * cy) / by + 0.5); n1 = floor((x - n3 * cx - n2 * bx) / ax + 0.5)
  sx = -n1 * ax - n2 * bx - n3 * cx; sy = -n2 * by - n3 * cy; sz = -n3 * cz
  return dist(x + sx, y + sy, z + sz)
}
function apart(i, k) { return dist(X[i] - X[k], Y[i] - Y[k], Z[i] - Z[k]) }
function gap(i, k,  d, e) {
  d = apart(i, k); if (!ax || d <= 1) return d
  e = shift(i, k); return e < d ? e : d
}
# Moves atom i by whole cells next to atom r when only that brings it within the limit.
function near(i, r, limit,  d) {
  d = apart(i, r)
  if (d <= limit || !ax || shift(i, r) > limit) return d
  X[i] += sx; Y[i] += sy; Z[i] += sz
  if (!(i in moved)) { moved[i] = 1; nmoved++ }
  return 0
}
# Puts residue j together round its atom hub; bond by bond in a cell not much larger than it.
function gather(j, hub,  i, n, m, p, limit, placed, done) {
  placed[m = 1] = hub; done[hub] = 1
  if (ax && small < 2 * SPREAD) for (n = 1; n <= m; n++) {
    p = placed[n]
    for (i = from[j]; i <= upto[j]; i++) if ((i in isatom) && !(i in done)) {
      limit = hydrogen(line[i]) || hydrogen(line[p]) ? 1.4 : LINK
      if (gap(i, p) < limit) { near(i, p, limit); done[i] = 1; placed[++m] = i }
    }
  }
  for (i = from[j]; i <= upto[j]; i++) if ((i in isatom) && !(i in done)) near(i, hub, SPREAD)
}
function limit_of(i) { return trim(substr(line[i], 13, 4)) ~ /^S/ ? BOND : LINK }
# A ligand bonded to a chain goes where the chain went.
function ligands(  i, j, k, h, hit, nf, fresh, nn, reached, loose, any, count, before) {
  if (!ax) return
  for (j = 1; j <= nr; j++) count[res(j)]++
  for (j = 1; j <= nr; j++) if (natoms[j] > 1 && !backbone(j) && !joined(j) && !joined(j - 1) && !sugar(j, "C3") &&
                                !(res(j) in iswater) && count[res(j)] <= CROWD) { loose[j] = 1; any = 1 }
  if (!any) return
  for (j = 1; j <= nr; j++) if (backbone(j)) for (i = from[j]; i <= upto[j]; i++)
    if ((i in isatom) && (trim(substr(line[i], 13, 4)) in anchor)) fresh[++nf] = i
  while (nf) {
    nn = 0
    for (j = 1; j <= nr; j++) if (j in loose) {
      hit = 0
      for (i = from[j]; i <= upto[j] && !hit; i++) if ((i in isatom) && !hydrogen(line[i]))
        for (k = 1; k <= nf; k++) if (gap(i, fresh[k]) < limit_of(fresh[k])) { hit = i; h = fresh[k]; break }
      if (!hit) continue
      before = nmoved; near(hit, h, limit_of(h)); gather(j, hit)
      if (nmoved > before) note(who(j) " goes to the chain it is bonded to")
      delete loose[j]
      for (i = from[j]; i <= upto[j]; i++) if ((i in isatom) && !hydrogen(line[i])) reached[++nn] = i
    }
    for (k = 1; k <= nn; k++) fresh[k] = reached[k]
    nf = nn
  }
}
function bonded(j, a,  i, k, g, n, d) {
  if (!((j, a) in has)) return 0
  i = has[j, a]
  for (k = 1; k <= nr; k++) if (k != j && !backbone(k) && !(res(k) in iswater))
    for (g = from[k]; g <= upto[k]; g++) if ((g in isatom) && !hydrogen(line[g])) {
      n = trim(substr(line[g], 13, 4)); sub(/[0-9]+$/, "", n)
      if (n in ismetal) continue
      d = gap(g, i)
      if (d < limit_of(i)) { link_of[++nlinks] = sprintf("%s is bonded to %s (%.2f nm), ", who(j), who(k), d / 10) LINKED; return 1 }
    }
  return 0
}
# A residue without N, CA and C goes on with the chain at that atom of residue j.
function tied(j, k, a,  i) {
  if (k < 1 || k > nr || part_of[j] != part_of[k] || substr(id[j], 5, 1) != substr(id[k], 5, 1) || backbone(k) ||
      (res(k) in iswater)) return 0
  for (i = from[k]; i <= upto[k]; i++) if ((i in isatom) && gap(i, has[j, a]) < LINK) return 1
  return 0
}
function got(j, a) { return ((j, a) in has) || ((j, substr(a, length(a)) substr(a, 1, length(a) - 1)) in has) }
# The state the hydrogens (or the name) in the file give residue j, "" for the usual one.
function state(j,  r, k, d, e) {
  r = trim(substr(id[j], 1, 4))
  if (r == "HIS") { d = got(j, "HD1"); e = got(j, "HE2"); return d && e ? "HISH" : d ? "HISD" : e ? "HISE" : "" }
  if (r == "ASPH" || (r == "ASP" && (got(j, "HD1") || got(j, "HD2")))) return "ASPH"
  if (r == "GLUH" || (r == "GLU" && (got(j, "HE1") || got(j, "HE2")))) return "GLUH"
  if (r == "LYS" && got(j, "HZ1") + got(j, "HZ2") + got(j, "HZ3") == 2 && !bonded(j, "NZ")) return "LYSN"
  if (r != "CYS" || !turning || !((j, "SG") in has) || got(j, "HG") || got(j, "HG1") ||
      !(got(j, "HB1") || got(j, "HB2") || got(j, "HB3"))) return ""
  for (k = 1; k <= nr; k++)
    if (k != j && (res(k) == "CYS" || res(k) == "CYX") && ((k, "SG") in has) && gap(has[j, "SG"], has[k, "SG"]) < BOND) return ""
  if (bonded(j, "SG")) return ""
  return "CYM"
}
# A residue called ASPH or GLUH would still get an answer in a menu.
function usual(j,  i) {
  if (substr(id[j], 1, 4) ~ /^(ASPH|GLUH)$/)
    for (i = from[j]; i <= upto[j]; i++) if (i in isatom) called[i] = res(j)
}
function isatomline(l) { return l ~ /^(ATOM  |HETATM)/ }
function some(list, n) { return list (n > LISTED ? " and " (n - LISTED) " more" : "") }
# One alternate location for the lines first to last, all of one residue number.
function place(first, last,  i, k, m, c, a, l, nc, cs, ne, every, have, pick, kind, all, lacks, need, who, kinds, main, lent, on, n) {
  for (i = first; i <= last; i++) {
    l = raw[i]; c = substr(l, 17, 1)
    if (!isatomline(l) || c !~ /[^ \t]/) continue
    if (!((c, "") in have)) { have[c, ""] = 1; cs[++nc] = c }
    a = trim(substr(l, 13, 4))
    if (hydrogen(l)) continue
    a = substr(l, 18, 3) a; have[c, a] = 1
    if (!(a in every)) { every[a] = 1; ne++ }
  }
  if (nc < 2) return
  for (k = 1; k <= nc && pick == ""; k++) {
    all = 1; for (a in every) if (!((cs[k], a) in have)) all = 0
    if (all) pick = cs[k]
  }
  if (pick == "") pick = cs[1]
  for (i = first; i <= last; i++) if (isatomline(raw[i]) && substr(raw[i], 17, 1) == pick) {
    kind = substr(raw[i], 18, 3); if (who == "") who = kind; kinds[kind] = 1
  }
  main = who
  for (a in every) if (!((pick, a) in have) && (substr(a, 1, 3) in kinds)) { lacks[a] = 1; need = 1 }
  for (i = first; i <= last; i++) if (isatomline(raw[i]) && substr(raw[i], 17, 1) ~ /[^ \t]/) {
    a = substr(raw[i], 18, 3) trim(substr(raw[i], 13, 4))
    if ((a in lacks) && !(a in lent)) lent[a] = substr(raw[i], 17, 1)
  }
  for (i = first; i <= last; i++) {
    l = raw[i]; c = substr(l, 17, 1)
    if (!isatomline(l)) continue
    if (c !~ /[^ \t]/) {
      if (!(substr(l, 18, 3) in kinds)) raw[i] = substr(l, 1, 17) main substr(l, 21)
      continue
    }
    if (c != pick && hydrogen(l)) {
      n = trim(substr(l, 13, 4)); if (n ~ /^[0-9]/) n = substr(n, 2) substr(n, 1, 1)
      on = ""
      for (a in every) if (substr(a, 1, 3) == substr(l, 18, 3) && length(a) > 4 && length(a) > length(on) &&
                           index(substr(n, 2), substr(a, 5)) == 1) on = a
      if (on == "" || !(on in lent) || lent[on] != c) { dropped[i] = 1; continue }
    } else if (c != pick) {
      a = substr(l, 18, 3) trim(substr(l, 13, 4))
      if (!(a in lacks)) { dropped[i] = 1; continue }
      delete lacks[a]
    }
    raw[i] = substr(l, 1, 16) " " substr(l, 18)
  }
  l = raw[first]; c = substr(l, 22, 1)
  who = trim(who) " " trim(substr(l, 23, 5)) (c ~ /[^ \t]/ ? " chain " c : "")
  if (!(pick in nused)) order[++npick] = pick
  if (++nused[pick] <= LISTED) used[pick] = used[pick] (nused[pick] > 1 ? ", " : "") who
  if (need && ++nmixed <= LISTED) mixed = mixed (nmixed > 1 ? ", " : "") who
}
function one_place(  i, g, last, key, open, models) {
  for (i = 1; i <= nraw; i++) if (raw[i] ~ /^MODEL/) models++
  if (models > 1) {
    warn(sprintf(MODELS, models))
    for (i = 1; i <= nraw; i++) if (raw[i] ~ /^ENDMDL/) nraw = i
  }
  for (i = 1; i <= nraw; i++) {
    if (raw[i] ~ /^(TER|END)/) { if (open) place(open, last); open = 0 }
    if (!isatomline(raw[i])) continue
    if (open && substr(raw[i], 22, 6) != key) { place(open, last); open = 0 }
    if (!open) { open = i; key = substr(raw[i], 22, 6) }
    last = i
  }
  if (open) place(open, last)
  for (i = 1; i <= npick; i++)
    note("alternate locations: " order[i] " is used, the others are left out, in " some(used[order[i]], nused[order[i]]))
  if (nmixed) warn("No alternate location is complete in " some(mixed, nmixed) ": the atoms the first one lacks are taken from another. Look at the bonds there.")
}
function take(l,  key, a) {
  line[++nl] = l
  if (l ~ /^CRYST1/ && !ax) vectors(l)
  if (l ~ /^(TER|END)/) np++
  if (!isatomline(l)) return
  key = substr(l, 18, 10)
  if (!nr || id[nr] != key || part_of[nr] != np + 0) { id[++nr] = key; part_of[nr] = np + 0; from[nr] = nl }
  a = trim(substr(l, 13, 4)); upto[nr] = nl; isatom[nl] = 1; natoms[nr]++; aname[nr] = a
  if (!((nr, a) in has)) has[nr, a] = nl
  X[nl] = substr(l, 31, 8) + 0; Y[nl] = substr(l, 39, 8) + 0; Z[nl] = substr(l, 47, 8) + 0
}
function who(j) { return trim(res(j)) " " num(j) chain(j) }
function holds(k, a, i) { return ((k, a) in has) && apart(has[k, a], i) < HOLDS }
function bridges(  j, k, n, unit, sulfur, d) {
  for (j = 1; j <= nr; j++) {
    unit[j] = j > 1 && part_of[j] == part_of[j - 1] && substr(id[j], 5, 1) == substr(id[j - 1], 5, 1) &&
              !(from[j] in cut) ? unit[j - 1] : j
    if ((res(j) == "CYS" || res(j) == "CYX") && ((j, "SG") in has)) sulfur[++n] = j
  }
  for (j = 1; j < n; j++) for (k = j + 1; k <= n; k++) {
    d = apart(has[sulfur[j], "SG"], has[sulfur[k], "SG"])
    if (d < BOND && (merge == "" || merge == "0") && unit[sulfur[j]] != unit[sulfur[k]])
      warn(sprintf("%s and %s are bridged (%.2f nm), ", who(sulfur[j]), who(sulfur[k]), d / 10) BRIDGE)
    else if (d >= BOND && ax && gap(has[sulfur[j], "SG"], has[sulfur[k], "SG"]) < BOND)
      warn(who(sulfur[j]) " and " who(sulfur[k]) " " WALL)
  }
}
function metals(  j, k, s) {
  for (j = 1; j <= nr; j++) if (natoms[j] == 1 && (aname[j] in ismetal)) {
    s = ""
    for (k = 1; k <= nr; k++)
      if (!(k in settled) && ((res(k) == "CYS" && holds(k, "SG", from[j])) ||
                              (res(k) == "HIS" && (holds(k, "ND1", from[j]) || holds(k, "NE2", from[j])))))
        s = s (s == "" ? "" : ", ") who(k)
    if (s != "") warn(who(j) " is held by " s ". " METAL)
  }
}
BEGIN {
@@SETUP@@}
part == "long" {
  if (match($0, /Long Bond \([0-9]+-[0-9]+ = [0-9.]+ nm\)/)) {
    s = substr($0, RSTART, RLENGTH); if (s in seen) next
    seen[s] = 1; nlong++; sub(/.*= /, "", s); if (s + 0 > most) most = s + 0
  }
  next
}
{ raw[++nraw] = $0 }
END {
  if (part == "long") {
    if (nlong) warn(sprintf("pdb2gmx made bonds that are far too long: %d, the longest %.2f nm. Atoms are missing or in the wrong place there; the output names them after \"Long Bond\".", nlong, most))
    exit
  }
  one_place()
  for (i = 1; i <= nraw; i++) if (!(i in dropped)) take(raw[i])
  for (j = 1; j <= nr; j++) {               # the names of CHARMM in the caps
    if (res(j) == "ACE" && !((j, "C") in has) && ((j, "CY") in has)) has[j, "C"] = has[j, "CY"]
    if ((res(j) in iscap) && !((j, "N") in has) && ((j, "NT") in has)) has[j, "N"] = has[j, "NT"]
  }
  for (j = 1; j <= nr; j++) {
    ends = link(j)
    if (!backbone(j) && !joined(j) && !ends && !sugar(j, "C3")) continue
    before = nmoved
    if (ends) {
      gone = num(j) ~ /^-?[0-9]+[^0-9]*$/ && num(j - 1) ~ /^-?[0-9]+[^0-9]*$/ ? num(j) - num(j - 1) - 1 : 0
      d = gone > 0 ? apart(e1, e2) : near(e2, e1, BOND)
      if (d > BOND) {
        cut[from[j]] = 1; strand = !joined(j - 1)
        if (strand) for (i = from[j]; i <= upto[j]; i++) if ((i in isatom) && (trim(substr(line[i], 13, 4)) in phosphate)) lost[i] = 1
        c = chain(j); s = trim(res(j - 1)) " " num(j - 1) " and " trim(res(j)) " " num(j) (c == "" ? "" : " of" c)
        if (gone > 0) s = sprintf("Between %s, %d residue%s missing (%.2f nm). ", s, gone, gone == 1 ? " is" : "s are", d / 10)
        else s = sprintf("%s follow each other in the file but are %.2f nm apart. ", s, d / 10)
        warn(s (strand ? STRAND : ADVICE))
      }
    }
    if (backbone(j)) hub = has[j, "CA"]
    else if (joined(j) || joined(j - 1)) hub = ((j, "N") in has) ? has[j, "N"] : from[j]
    else hub = ends ? e2 : sugar(j, "C3")
    if (backbone(j)) near(hub, has[j, "N"], BOND)
    gather(j, hub)
    s = substr(id[j], 5, 1) part_of[j]
    if (nmoved > before && said != s) {
      said = s
      c = substr(chain(j), 2)
      note((c == "" ? "the chain" : c) " is cut by the wall of its cell; it is put together from " trim(res(j)) " " num(j) " on")
    }
  }
  ligands()
  for (j = 1; j <= nr; j++) {
    r = res(j)
    if (((r == "SER" || r == "CYS") && (got(j, "HG") || got(j, "HG1"))) || (r == "THR" && got(j, "HG1")) ||
        (r == "TYR" && got(j, "HH"))) turning = 1
  }
  for (j = 1; j <= nr; j++) {
    s = backbone(j) ? state(j) : ""
    if (s == "") continue
    name = !family ? "" : (s in own) ? own[s] : s
    what = who(j) ": " told[s]
    if (name == "-") { warn(what " in the file. " sprintf(MENU, ff)); usual(j); continue }
    if (name == "" || ((name in noend) && ff ~ /^amber/ &&
                       (((!joined(j - 1) || (from[j] in cut)) && !tied(j, j - 1, "N")) ||
                        ((!joined(j) || (from[j + 1] in cut)) && !tied(j, j + 1, "C"))))) {
      warn(what " in the file. " ff " has no such residue" (name == "" ? "" : " at a chain end") ": it gets its usual state.")
      usual(j)
      continue
    }
    note(what ", as in the file (called " name ")"); settled[j] = 1
    for (i = from[j]; i <= upto[j]; i++) if (i in isatom) called[i] = name
  }
  for (i = 1; i <= nlinks; i++) warn(link_of[i])
  bridges()
  metals()
  for (i = 1; i <= nl; i++) {
    l = line[i]
    if (i in cut) print "TER"
    if (i in lost) continue
    if (i in moved) l = substr(l, 1, 30) sprintf("%8.3f%8.3f%8.3f", X[i], Y[i], Z[i]) substr(l, 55)
    if (i in called) l = substr(l, 1, 17) sprintf("%-4s", called[i]) substr(l, 22)
    print l
  }
}
""".replace('@@SETUP@@', setup, 1)
