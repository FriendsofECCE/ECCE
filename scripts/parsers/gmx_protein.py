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


def dist(p, q):
    """math.dist came with Python 3.8; a compute machine may have 3.6."""
    return math.sqrt(sum((a - b) ** 2 for a, b in zip(p, q)))


def vectors(line):
    """The cell of a CRYST1 line, None when it is no real cell."""
    try:
        a, b, c, al, be, ga = [float(line[i:j]) for i, j in ((6, 15), (15, 24), (24, 33), (33, 40), (40, 47), (47, 54))]
    except ValueError:
        return None
    if min(a, b, c) < 10 or min(al, be, ga) <= 0:
        return None
    ca, cb, cg = [math.cos(x * math.pi / 180) for x in (al, be, ga)]
    sg = math.sin(ga * math.pi / 180)
    cy = (ca - cb * cg) / sg
    return a, b * cg, b * sg, c * cb, c * cy, c * math.sqrt(max(1 - cb * cb - cy * cy, 1e-6))


def own_names(ff):
    return next((names for pattern, names in OWN_NAMES if re.search(pattern, ff)), None)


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
                if name.lstrip(b'0123456789')[:1] not in (b'H', b'D'):
                    atoms.append((first[i][17:20], name))
                    if atoms[-1] not in every:
                        every.append(atoms[-1])
        if len(have) < 2:
            continue
        whole = [c for c in have if set(have[c]) == set(every)]
        pick = whole[0] if whole else next(iter(have))
        kinds = [first[i][17:20] for i in group if first[i][16:17] == pick]
        lacks = [a for a in every if a not in have[pick] and a[0] in kinds]
        for i in group:
            c, atom = first[i][16:17], (first[i][17:20], first[i][12:16].strip())
            if not c.strip():
                continue
            if c != pick and atom not in lacks:
                drop.add(i)
                continue
            if c != pick:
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

    def near(i, ref, limit):
        """Moves atom i by whole cells next to ref when only that brings it within the limit."""
        p = at(i)
        d = dist(p, ref)
        if d <= limit or not cell:
            return d
        ax, bx, by, cx, cy, cz = cell
        x, y, z = [q - r for q, r in zip(p, ref)]
        n3 = math.floor(z / cz + 0.5)
        y, x = y - n3 * cy, x - n3 * cx
        n2 = math.floor(y / by + 0.5)
        x -= n2 * bx
        n1 = math.floor(x / ax + 0.5)
        s = (-n1 * ax - n2 * bx - n3 * cx, -n2 * by - n3 * cy, -n3 * cz)
        if dist([q + t for q, t in zip(p, s)], ref) > limit:
            return d
        old = moved.get(i, (0, 0, 0))
        moved[i] = [q + t for q, t in zip(old, s)]
        return 0

    breaks, said = {}, ''
    for j in range(len(keys)):
        if not (backbone(j) or joined(j) or joined(j - 1)):
            continue
        before = len(moved)
        if joined(j - 1):
            d = near(atoms[j]['N'], at(atoms[j - 1]['C']), BOND)
            if d > BOND:
                breaks[rows[j][0]] = 1
                try:
                    gone = int(re.sub(r'\D+$', '', number(j))) - int(re.sub(r'\D+$', '', number(j - 1))) - 1
                except ValueError:
                    gone = 0
                pair = '{} {} and {} {}{}'.format(res(j - 1), number(j - 1), res(j), number(j), chain(j))
                warnings.append((('Between {}, {} residue{} missing ({:.2f} nm). '.format(
                    pair, gone, ' is' if gone == 1 else 's are', d / 10) if gone > 0 else
                    '{} follow each other in the file but are {:.2f} nm apart. '.format(pair, d / 10))) + ADVICE)
        if backbone(j):
            near(atoms[j]['CA'], at(atoms[j]['N']), BOND)
        hub = at(atoms[j].get('CA' if backbone(j) else 'N', rows[j][0]))
        for i in rows[j]:
            near(i, hub, SPREAD)
        if len(moved) > before and said != keys[j][1][4:5] + b'%d' % keys[j][0]:
            said = keys[j][1][4:5] + b'%d' % keys[j][0]
            notes.append('{} is cut by the wall of its cell; it is put together from {} {} on'.format(
                chain(j)[4:] or 'the chain', res(j), number(j)))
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
        if r == 'LYS' and has(j, 'HZ1') + has(j, 'HZ2') + has(j, 'HZ3') == 2:
            return 'LYSN'
        if r == 'CYS' and turning and has(j, 'HB1', 'HB2', 'HB3') and not has(j, 'HG', 'HG1') and 'SG' in atoms[j]:
            if not any(k != j and dist(at(atoms[j]['SG']), at(atoms[k]['SG'])) < BOND
                       for k in range(len(keys)) if res(k) == 'CYS' and 'SG' in atoms[k]):
                return 'CYM'
        return ''

    # a file from X-rays may lack only the hydrogens that can turn: then a Cys without HG says nothing
    turning = any((res(j) in ('SER', 'CYS') and has(j, 'HG', 'HG1')) or (res(j) == 'THR' and has(j, 'HG1')) or
                  (res(j) == 'TYR' and has(j, 'HH')) for j in range(len(keys)))
    own, names, settled = own_names(ff), {}, set()
    for j in range(len(keys)):
        s = state(j) if backbone(j) else ''
        if not s:
            continue
        inside = [joined(k) and rows[k + 1][0] not in breaks for k in (j - 1, j)]
        name = '' if own is None else own.get(s, s)
        who = '{} {}{}: {}'.format(res(j), number(j), chain(j).replace(' of', ''), STATES[s])
        if name == '-':
            warnings.append('{} in the file. {}'.format(who, MENU.format(ff)))
            continue
        if not name or (name in NO_END and ff.startswith('amber') and not all(inside)):
            warnings.append('{} in the file. {} has no such residue{}: it gets its usual state.'.format(
                who, ff, ' at a chain end' if name else ''))
            continue
        settled.add(j)
        notes.append('{}, as in the file (called {})'.format(who, name))
        for i in rows[j]:
            names[i] = name.ljust(4).encode('ascii')

    def who(j):
        return '{} {}{}'.format(res(j).strip(), number(j), chain(j).replace(' of', ''))

    def apart(j, a, k, b):
        return dist(at(atoms[j][a]), at(atoms[k][b]))

    unit, sulfur = [], []
    for j in range(len(keys)):
        same = j and keys[j][0] == keys[j - 1][0] and keys[j][1][4:5] == keys[j - 1][1][4:5] and rows[j][0] not in breaks
        unit.append(unit[-1] if same else j)
        if res(j) in ('CYS', 'CYX') and 'SG' in atoms[j]:
            sulfur.append(j)
    for n, j in enumerate(sulfur if not merge else []):
        for k in sulfur[n + 1:]:
            if unit[j] != unit[k] and apart(j, 'SG', k, 'SG') < BOND:
                warnings.append('{} and {} are bridged ({:.2f} nm), {}'.format(
                    who(j), who(k), apart(j, 'SG', k, 'SG') / 10, BRIDGE))
    for j in range(len(keys)):
        if len(rows[j]) != 1 or not set(atoms[j]) & set(METALS):
            continue
        metal = list(atoms[j])[0]
        holds = [who(k) for k in range(len(keys)) if k not in settled and
                 any(a in atoms[k] and apart(k, a, j, metal) < HOLDS
                     for a in {'CYS': ['SG'], 'HIS': ['ND1', 'NE2']}.get(res(k), []))]
        if holds:
            warnings.append('{} is held by {}. {}'.format(who(j), ', '.join(holds), METAL))
    out = []
    for i, line in enumerate(lines):
        if i in breaks:
            out.append(b'TER')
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
  if (a < 10 || b < 10 || c < 10 || ca <= 0 || cb <= 0 || cg <= 0) return
  r = atan2(0, -1) / 180; sg = sin(cg * r); ca = cos(ca * r); cb = cos(cb * r); cg = cos(cg * r)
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
# Moves atom i by whole cells next to atom r when only that brings it within the limit.
function near(i, r, limit,  x, y, z, d, n1, n2, n3, sx, sy, sz) {
  x = X[i] - X[r]; y = Y[i] - Y[r]; z = Z[i] - Z[r]; d = dist(x, y, z)
  if (d <= limit || !ax) return d
  n3 = floor(z / cz + 0.5); n2 = floor((y - n3 * cy) / by + 0.5); n1 = floor((x - n3 * cx - n2 * bx) / ax + 0.5)
  sx = -n1 * ax - n2 * bx - n3 * cx; sy = -n2 * by - n3 * cy; sz = -n3 * cz
  if (dist(x + sx, y + sy, z + sz) > limit) return d
  X[i] += sx; Y[i] += sy; Z[i] += sz
  if (!(i in moved)) { moved[i] = 1; nmoved++ }
  return 0
}
function got(j, a) { return ((j, a) in has) || ((j, substr(a, length(a)) substr(a, 1, length(a) - 1)) in has) }
# The state the hydrogens (or the name) in the file give residue j, "" for the usual one.
function state(j,  r, k, d, e) {
  r = trim(substr(id[j], 1, 4))
  if (r == "HIS") { d = got(j, "HD1"); e = got(j, "HE2"); return d && e ? "HISH" : d ? "HISD" : e ? "HISE" : "" }
  if (r == "ASPH" || (r == "ASP" && (got(j, "HD1") || got(j, "HD2")))) return "ASPH"
  if (r == "GLUH" || (r == "GLU" && (got(j, "HE1") || got(j, "HE2")))) return "GLUH"
  if (r == "LYS" && got(j, "HZ1") + got(j, "HZ2") + got(j, "HZ3") == 2) return "LYSN"
  if (r != "CYS" || !turning || !((j, "SG") in has) || got(j, "HG") || got(j, "HG1") ||
      !(got(j, "HB1") || got(j, "HB2") || got(j, "HB3"))) return ""
  d = has[j, "SG"]
  for (k = 1; k <= nr; k++) if (k != j && res(k) == "CYS" && ((k, "SG") in has)) {
    e = has[k, "SG"]
    if (dist(X[d] - X[e], Y[d] - Y[e], Z[d] - Z[e]) < BOND) return ""
  }
  return "CYM"
}
function isatomline(l) { return l ~ /^(ATOM  |HETATM)/ }
function some(list, n) { return list (n > LISTED ? " and " (n - LISTED) " more" : "") }
# One alternate location for the lines first to last, all of one residue number.
function place(first, last,  i, k, m, c, a, l, nc, cs, ne, every, have, pick, kind, all, lacks, need, who, kinds) {
  for (i = first; i <= last; i++) {
    l = raw[i]; c = substr(l, 17, 1)
    if (!isatomline(l) || c !~ /[^ \t]/) continue
    if (!((c, "") in have)) { have[c, ""] = 1; cs[++nc] = c }
    a = trim(substr(l, 13, 4)); kind = a; sub(/^[0-9]+/, "", kind)
    if (kind ~ /^[HD]/) continue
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
  for (a in every) if (!((pick, a) in have) && (substr(a, 1, 3) in kinds)) { lacks[a] = 1; need = 1 }
  for (i = first; i <= last; i++) {
    l = raw[i]; c = substr(l, 17, 1)
    if (!isatomline(l) || c !~ /[^ \t]/) continue
    if (c != pick) {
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
function apart(i, k) { return dist(X[i] - X[k], Y[i] - Y[k], Z[i] - Z[k]) }
function holds(k, a, i) { return ((k, a) in has) && apart(has[k, a], i) < HOLDS }
function bridges(  j, k, n, unit, sulfur, d) {
  for (j = 1; j <= nr; j++) {
    unit[j] = j > 1 && part_of[j] == part_of[j - 1] && substr(id[j], 5, 1) == substr(id[j - 1], 5, 1) &&
              !(from[j] in cut) ? unit[j - 1] : j
    if ((res(j) == "CYS" || res(j) == "CYX") && ((j, "SG") in has)) sulfur[++n] = j
  }
  for (j = 1; j < n; j++) for (k = j + 1; k <= n; k++) if (unit[sulfur[j]] != unit[sulfur[k]]) {
    d = apart(has[sulfur[j], "SG"], has[sulfur[k], "SG"])
    if (d < BOND) warn(sprintf("%s and %s are bridged (%.2f nm), ", who(sulfur[j]), who(sulfur[k]), d / 10) BRIDGE)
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
  for (j = 1; j <= nr; j++) {
    if (!backbone(j) && !joined(j) && !joined(j - 1)) continue
    before = nmoved
    if (joined(j - 1)) {
      d = near(has[j, "N"], has[j - 1, "C"], BOND)
      if (d > BOND) {
        cut[from[j]] = 1; gone = num(j) - num(j - 1) - 1
        c = chain(j); s = res(j - 1) " " num(j - 1) " and " res(j) " " num(j) (c == "" ? "" : " of" c)
        if (gone > 0) s = sprintf("Between %s, %d residue%s missing (%.2f nm). ", s, gone, gone == 1 ? " is" : "s are", d / 10)
        else s = sprintf("%s follow each other in the file but are %.2f nm apart. ", s, d / 10)
        warn(s ADVICE)
      }
    }
    hub = backbone(j) ? has[j, "CA"] : ((j, "N") in has) ? has[j, "N"] : from[j]
    if (backbone(j)) near(hub, has[j, "N"], BOND)
    for (i = from[j]; i <= upto[j]; i++) if (i in isatom) near(i, hub, SPREAD)
    s = substr(id[j], 5, 1) part_of[j]
    if (nmoved > before && said != s) {
      said = s
      c = substr(chain(j), 2)
      note((c == "" ? "the chain" : c) " is cut by the wall of its cell; it is put together from " res(j) " " num(j) " on")
    }
  }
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
    if (name == "-") { warn(what " in the file. " sprintf(MENU, ff)); continue }
    if (name == "" || ((name in noend) && ff ~ /^amber/ &&
                       (!joined(j - 1) || (from[j] in cut) || !joined(j) || (from[j + 1] in cut)))) {
      warn(what " in the file. " ff " has no such residue" (name == "" ? "" : " at a chain end") ": it gets its usual state.")
      continue
    }
    note(what ", as in the file (called " name ")"); settled[j] = 1
    for (i = from[j]; i <= upto[j]; i++) if (i in isatom) called[i] = name
  }
  if (merge == "0") bridges()
  metals()
  for (i = 1; i <= nl; i++) {
    l = line[i]
    if (i in cut) print "TER"
    if (i in moved) l = substr(l, 1, 30) sprintf("%8.3f%8.3f%8.3f", X[i], Y[i], Z[i]) substr(l, 55)
    if (i in called) l = substr(l, 1, 17) sprintf("%-4s", called[i]) substr(l, 22)
    print l
  }
}
""".replace('@@SETUP@@', setup, 1)
