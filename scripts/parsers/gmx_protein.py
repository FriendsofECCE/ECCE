"""What GROMACS Prepare settles in a protein's file before pdb2gmx sees it,
shared by gromacs.launchpp and gensub.

pdb2gmx joins every residue to the next one of its chain, however far apart
they are.  A TER line ends the chain at a gap; a chain cut by the wall of its
cell is put together instead.  With -ignh it also forgets which residues the
file's hydrogens protonate, so those get the name of that state.  Everything
done is said; nothing stops.  The job may have no python3, so awk_program()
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


def rewrite(text, ff):
    """The PDB text for pdb2gmx, what was changed, and what the user should look at."""
    lines = text.encode('utf-8', 'surrogateescape').split(b'\n')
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
    notes, warnings, moved = [], [], {}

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
    own, names = own_names(ff), {}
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
        notes.append('{}, as in the file (called {})'.format(who, name))
        for i in rows[j]:
            names[i] = name.ljust(4).encode('ascii')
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
    """Run as `awk -v ff=NAME -f x.awk in.pdb`, or with part=long on pdb2gmx's
    output; what there is to say goes to stderr."""
    setup = '  split("{}", w, " "); for (i in w) iscap[w[i]] = 1\n'.format(' '.join(CAPS))
    setup += '  BOND = {}; SPREAD = {}\n  ADVICE = "{}"\n  MENU = "{}"\n'.format(
        BOND, SPREAD, ADVICE, MENU.replace('{}', '%s'))
    setup += ''.join('  told["{}"] = "{}"\n'.format(*s) for s in sorted(STATES.items()))
    setup += '  split("{}", w, " "); for (i in w) noend[w[i]] = 1\n'.format(' '.join(NO_END))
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
BEGIN {
@@SETUP@@}
part == "long" {
  if (match($0, /Long Bond \([0-9]+-[0-9]+ = [0-9.]+ nm\)/)) {
    s = substr($0, RSTART, RLENGTH); if (s in seen) next
    seen[s] = 1; nlong++; sub(/.*= /, "", s); if (s + 0 > most) most = s + 0
  }
  next
}
{ line[++nl] = $0 }
/^CRYST1/ && !ax { vectors($0) }
/^(TER|END)/ { np++ }
/^(ATOM  |HETATM)/ {
  key = substr($0, 18, 10)
  if (!nr || id[nr] != key || part_of[nr] != np + 0) { id[++nr] = key; part_of[nr] = np + 0; from[nr] = nl }
  a = trim(substr($0, 13, 4)); upto[nr] = nl; isatom[nl] = 1
  if (!((nr, a) in has)) has[nr, a] = nl
  X[nl] = substr($0, 31, 8) + 0; Y[nl] = substr($0, 39, 8) + 0; Z[nl] = substr($0, 47, 8) + 0
}
END {
  if (part == "long") {
    if (nlong) warn(sprintf("pdb2gmx made bonds that are far too long: %d, the longest %.2f nm. Atoms are missing or in the wrong place there; the output names them after \"Long Bond\".", nlong, most))
    exit
  }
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
    who = res(j) " " num(j) chain(j) ": " told[s]
    if (name == "-") { warn(who " in the file. " sprintf(MENU, ff)); continue }
    if (name == "" || ((name in noend) && ff ~ /^amber/ &&
                       (!joined(j - 1) || (from[j] in cut) || !joined(j) || (from[j + 1] in cut)))) {
      warn(who " in the file. " ff " has no such residue" (name == "" ? "" : " at a chain end") ": it gets its usual state.")
      continue
    }
    note(who ", as in the file (called " name ")")
    for (i = from[j]; i <= upto[j]; i++) if (i in isatom) called[i] = name
  }
  for (i = 1; i <= nl; i++) {
    l = line[i]
    if (i in cut) print "TER"
    if (i in moved) l = substr(l, 1, 30) sprintf("%8.3f%8.3f%8.3f", X[i], Y[i], Z[i]) substr(l, 55)
    if (i in called) l = substr(l, 1, 17) sprintf("%-4s", called[i]) substr(l, 22)
    print l
  }
}
""".replace('@@SETUP@@', setup, 1)
