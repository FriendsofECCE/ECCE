"""Capped chain ends (ACE, NME, NH2 ...) for pdb2gmx, shared by gromacs.launchpp and gensub.

pdb2gmx puts a charged end on a cap unless its -ter menu is answered "None",
and the number of "None" differs between force fields: the menus are read,
then answered.  The job may have no python3, so awk_program() says the same, and
the shell text around it is here once, for the job and for the check before it.
"""
import re

METHYLAMIDE = ['NME', 'NAC', 'CT3', 'NMA']      # one cap, a name per force field
NAMES = ['ACE', 'NH2'] + METHYLAMIDE
# Nucleotides.  CHARMM has ends for strands, but pdb2gmx takes the first of its menu, a protein's.
STRAND = "(D?[ACGTU]|R[ACGU]|ADE|CYT|GUA|THY|URA)[35]?"
STRAND_LINE = '^(ATOM  |HETATM).{11} *' + STRAND + ' '

# Each line is one atom of the cap under the names files and force fields use.
ATOMS = {
    'ACE': ['CH3 CA CAY CM', 'C CY', 'O OY',
            'HH31 1HH3 H1 HA1 HY1', 'HH32 2HH3 H2 HA2 HY2', 'HH33 3HH3 H3 HA3 HY3'],
    'NME': ['N NT', 'H HN HN1 HN2 HNT', 'CH3 CA CAT CM C',
            'HH31 1HH3 H1 HA1 HT1', 'HH32 2HH3 H2 HA2 HT2', 'HH33 3HH3 H3 HA3 HT3'],
    'NH2': ['N NT', 'H1 HN1 HT1 1H', 'H2 HN2 HT2 2H'],
}


def kind(res):
    return 'NME' if res in METHYLAMIDE else res


def is_cap(res, atoms):
    """NMA is also the name of the whole molecule N-methylacetamide, which has an O."""
    k = kind(res)
    if k == 'ACE':
        return 'N' not in atoms
    return bool({'N', 'NT'} & atoms) and not (atoms & ({'O'} if k == 'NME' else {'C', 'CA'}))


def entries(rtp):
    """{cap residue: its atom names} of a force field's .rtp text."""
    found, res, part = {}, '', ''
    for line in rtp.split('\n'):
        line = line.split(';')[0].strip()
        m = re.match(r'\[\s*(\S+)\s*\]', line)
        if m:
            if m[1] in NAMES:
                res = m[1]
                found[res] = set()
            elif m[1] != 'atoms' and not re.match(r'(bonds|angles|dihedrals|impropers|exclusions|cmap)$', m[1]):
                res = ''
            part = m[1]
        elif res and part == 'atoms' and line:
            found[res].add(line.split()[0])
    return {r: a for r, a in found.items() if is_cap(r, a)}


def rewrite(text, rtp, ff):
    """The PDB text with the force field's names for the caps, and a note for each cap."""
    known = entries(rtp)
    lines = text.encode('utf-8', 'surrogateescape').split(b'\n')
    atoms, order, part, parts = {}, [], 0, []       # two chains with one name can share a number
    for line in lines:
        parts.append(part)
        if line.startswith((b'TER', b'END')):
            part += 1
        if line.startswith((b'ATOM  ', b'HETATM')) and line[17:20].decode('latin-1') in NAMES:
            key = (part, line[17:27])
            if key not in atoms:
                order.append(key)
            atoms.setdefault(key, set()).add(line[12:16].decode('latin-1').strip())
    notes, new = [], {}
    for whole in order:
        key = whole[1]
        res = key[:3].decode('ascii')
        if not is_cap(res, atoms[whole]):
            continue
        choice = [res] + (METHYLAMIDE if kind(res) == 'NME' else [])
        name = next((r for r in choice if r in known), '')
        note = 'capped end {} {}'.format(res, key[5:].decode('latin-1').strip())
        chain = key[4:5].decode('latin-1').strip()
        note += ' chain ' + chain if chain else ''
        if name and name != res:
            note += ', called {} in {}'.format(name, ff)
        elif rtp and not name:
            note += ': the force field {} has no such cap'.format(ff)
        notes.append(note)
        if name:
            new[whole] = name
    for i, line in enumerate(lines):
        if not line.startswith((b'ATOM  ', b'HETATM')) or (parts[i], line[17:27]) not in new:
            continue
        name = new[parts[i], line[17:27]]
        atom = line[12:16].decode('latin-1').strip()
        for names in ATOMS[kind(name)]:
            names = names.split()
            if atom in names:
                atom = next((a for a in names if a in known[name]), atom)
                break
        cell = atom if len(atom) > 3 else ' ' + atom.ljust(3)
        lines[i] = line[:12] + cell.encode('latin-1') + line[16:17] + name.encode('ascii') + line[20:]
    return b'\n'.join(lines).decode('utf-8', 'surrogateescape'), notes


def acids(pdb):
    """The answers to pdb2gmx's -asp and -glu menus, 1 for a residue called ASPH or GLUH."""
    given, last = {'ASP': [], 'GLU': []}, None
    for line in pdb.split('\n'):
        if line.startswith(('TER', 'END')):
            last = None
        if line.startswith(('ATOM  ', 'HETATM')) and line[17:27] != last:
            last = line[17:27]
            if last[:3] in given and last[3:4] in (' ', 'H'):       # GLUC is another residue
                given[last[:3]].append('1' if last[3] == 'H' else '0')
    return given


def answers(menus, protonated=None):
    """The answer to each menu in turn, and the caps whose -ter menu has no "None"."""
    given, ends, cap, strand = [], [], '', False
    protonated = {k: list(v) for k, v in (protonated or {}).items()}
    for line in menus.split('\n'):
        m = re.match(r'Which (ASP|GLU)[A-Z]* ACID type do you want for residue', line)
        if m:
            left = protonated.get(m[1])
            given.append(left.pop(0) if left else '0')
            ends.append('')
            cap, strand = '', False
            continue
        m = re.match(r'Select (?:start|end) terminus type for (([^-\s]+)-\S+)', line)
        if m:
            cap = m[1] if m[2] in NAMES else ''
            strand = bool(re.match(STRAND + '$', m[2]))
            given.append('' if cap else '0')
            ends.append(m[1])
            continue
        m = re.match(r'\s*(\d+): None\s*$', line)
        if m and cap and not given[-1]:
            given[-1] = m[1]
        m = re.match(r"\s*(\d+): [35]('|TER)\s*$", line)
        if m and strand:
            given[-1], strand = m[1], False
    stuck = [e for e, a in zip(ends, given) if not a]
    return [a or '0' for a in given], stuck


def awk_program():
    """Run as `awk -v ff=NAME -f x.awk part=rtp ff.rtp part=pdb in.pdb`, or with
    part=acids in.pdb part=menus on pdb2gmx's menus, which gives the answers
    (status 3: no "None")."""
    setup = ['  cap["{}"] = "{}"\n'.format(n, kind(n)) for n in NAMES]
    setup.append('  nalt = split("{}", alt, " ")\n'.format(' '.join(METHYLAMIDE)))
    for k in sorted(ATOMS):
        setup.append('  nrow["{}"] = {}\n'.format(k, len(ATOMS[k])))
        for i, names in enumerate(ATOMS[k], 1):
            setup.append('  row["{}", {}] = "{}"\n'.format(k, i, names))
    return r"""function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s }
function isCap(r, set, key) {
  if (cap[r] == "ACE") return !((key, "N") in set)
  if (!((key, "N") in set) && !((key, "NT") in set)) return 0
  if (cap[r] == "NME") return !((key, "O") in set)
  return !((key, "C") in set) && !((key, "CA") in set)
}
function known(r) { return (r in seen) && isCap(r, has, r) }
function atomName(a, r,    i, j, k, n, m, w) {
  k = cap[r]
  for (i = 1; i <= nrow[k]; i++) {
    n = split(row[k, i], w, " "); m = 0
    for (j = 1; j <= n; j++) if (w[j] == a) m = 1
    if (!m) continue
    for (j = 1; j <= n; j++) if ((r, w[j]) in has) return w[j]
    return a
  }
  return a
}
BEGIN {
@@SETUP@@}
part == "rtp" {
  rtp = 1
  sub(/\r$/, ""); sub(/;.*/, ""); $0 = trim($0)
  if ($0 ~ /^\[/) {
    s = $0; gsub(/^\[[ \t]*|[ \t]*\].*$/, "", s)
    if (s in cap) { res = s; seen[s] = 1 }
    else if (s !~ /^(atoms|bonds|angles|dihedrals|impropers|exclusions|cmap)$/) res = ""
    sect = s
  } else if (res != "" && sect == "atoms" && $0 != "") has[res, $1] = 1
  next
}
part == "acids" {
  if ($0 ~ /^(TER|END)/) lastkey = ""
  if ($0 ~ /^(ATOM  |HETATM)/ && substr($0, 18, 10) != lastkey) {
    lastkey = substr($0, 18, 10); r = substr(lastkey, 1, 3)
    if ((r == "ASP" || r == "GLU") && substr(lastkey, 4, 1) ~ /[ H]/) acid[r, ++nacid[r]] = substr(lastkey, 4, 1) == "H" ? 1 : 0
  }
  next
}
part == "menus" && /^Which (ASP|GLU)[A-Z]* ACID type do you want for residue/ {
  r = substr($2, 1, 3); isc[++n] = 0; strand = 0; ans[n] = acid[r, ++asked[r]] + 0
  next
}
part == "menus" {
  if ($0 ~ /^Select (start|end) terminus type for /) {
    n++; end[n] = $6; r = $6; sub(/-.*/, "", r); isc[n] = (r in cap); strand = r ~ /^@@STRAND@@$/
  } else if (strand && $0 ~ /^[ \t]*[0-9]+: [35]('|TER)[ \t]*$/) { a = $1; sub(/:/, "", a); ans[n] = a; strand = 0
  } else if (n && isc[n] && !(n in ans) && $0 ~ /^[ \t]*[0-9]+: None[ \t]*$/) { a = $1; sub(/:/, "", a); ans[n] = a }
  next
}
{ line[++nl] = $0; tail[nl] = np + 0 }
/^(TER|END)/ { np++ }
/^(ATOM  |HETATM)/ && (substr($0, 18, 3) in cap) {
  key = substr($0, 18, 10) tail[nl]
  if (!(key in first)) { first[key] = 1; order[++nk] = key }
  got[key, trim(substr($0, 13, 4))] = 1
}
END {
  if (part == "menus") {
    for (i = 1; i <= n; i++) {
      if (isc[i] && !(i in ans)) { bad = 1; print end[i] > "/dev/stderr" }
      print ((i in ans) ? ans[i] : 0)
    }
    exit (bad ? 3 : 0)
  }
  for (i = 1; i <= nk; i++) {
    key = order[i]; r = substr(key, 1, 3)
    if (!isCap(r, got, key)) continue
    name = known(r) ? r : ""
    if (name == "" && cap[r] == "NME") for (j = nalt; j > 0; j--) if (known(alt[j])) name = alt[j]
    note = "capped end " r " " trim(substr(key, 6, 5))
    c = trim(substr(key, 5, 1)); if (c != "") note = note " chain " c
    if (name != "" && name != r) note = note ", called " name " in " ff
    else if (rtp && name == "") note = note ": the force field " ff " has no such cap"
    print "ECCE-PREPARE " note > "/dev/stderr"
    if (name != "") to[key] = name
  }
  for (i = 1; i <= nl; i++) {
    l = line[i]; key = substr(l, 18, 10) tail[i]
    if (l ~ /^(ATOM  |HETATM)/ && (key in to)) {
      a = atomName(trim(substr(l, 13, 4)), to[key])
      l = substr(l, 1, 12) (length(a) > 3 ? a : sprintf(" %-3s", a)) substr(l, 17, 1) to[key] substr(l, 21)
    }
    print l
  }
}
""".replace('@@SETUP@@', ''.join(setup), 1).replace('@@STRAND@@', STRAND)


def awk_file():
    return "cat > ecce_caps.awk << 'ECCE_AWK_END'\n" + awk_program() + "ECCE_AWK_END\n"


def shell_functions(out):
    return r'''# The force field's residues, looked for where pdb2gmx looks.
ffRtp() {
  top=`"$gmx" --version 2>/dev/null | sed -n 's/^Data prefix: *//p' | sed 's/ (source tree).*//'`
  printf '%s\n' . "$GMXLIB" "$top/share/gromacs/top" | tr ':' '\n' | while read -r d; do
    [ -n "$d" ] && ls "$d/${FF%.ff}.ff"/*.rtp > /dev/null 2>&1 || continue
    cat "$d/${FF%.ff}.ff"/*.rtp
    break
  done
}
# Its -asp and -glu menus are the only way to a protonated acid with some force
# fields.  pdb2gmx would charge a capped end.  Its -ter menus are answered "None" for a
# cap and 0, what it takes by itself, for the others.  It stops at the first
# cap answered wrongly, so each round may show the menus of one more chain.
capAnswers() {
  awk 'BEGIN { for (i = 0; i < 5000; i++) print 0 }' > prep.zeros
  : > prep.ter
  while :; do
    cat prep.ter prep.zeros > prep.answers
    "$@" > prep.menus 2>/dev/null < prep.answers
    awk -f ecce_caps.awk part=acids "$pdb" part=menus prep.menus > prep.ter2 2> prep.nonone
    if [ $? -ne 0 ]; then
      echo "The force field $FF offers no choice \"None\" for the capped end `head -n 1 prep.nonone`; choose another force field." >> @@OUT@@
      return 1
    fi
    cmp -s prep.ter prep.ter2 && return 0
    # every round must know more ends or it would go on for ever
    if [ -s prep.ter ] && [ `wc -l < prep.ter2` -le `wc -l < prep.ter` ]; then return 0; fi
    mv prep.ter2 prep.ter
  done
}
'''.replace('@@OUT@@', out)


def shell_menus(out, fail='exit 1'):
    """From $pdb, $FF, $WATER, $IGNH, $MERGE and $gmx: the options of pdb2gmx in $opts,
    the file it reads in $pdb and, with a menu, the answers in $prepIn."""
    text = r'''      opts=""
      [ "$IGNH" = 1 ] && opts="$opts -ignh"
      [ "$MERGE" = 1 ] && opts="$opts -merge all"
      menus=""
      if grep -E '^(ATOM  |HETATM).{11}(@@CAPS@@)' "$pdb" > /dev/null; then
        ffRtp > prep.rtp
        awk -v ff="$FF" -f ecce_caps.awk part=rtp prep.rtp part=pdb "$pdb" > prep_cap.pdb 2> prep.caps
        cat prep.caps >> @@OUT@@
        if [ -s prep.caps ]; then
          pdb=prep_cap.pdb
          menus=" -ter"
        fi
      fi
      # the ends CHARMM has for strands of DNA and RNA are only in the menu
      case $FF in
        charmm*) grep -E '@@STRAND@@' "$pdb" > /dev/null && menus=" -ter";;
      esac
      grep -E '^(ATOM  |HETATM).{11}ASPH' "$pdb" > /dev/null && menus="$menus -asp"
      grep -E '^(ATOM  |HETATM).{11}GLUH' "$pdb" > /dev/null && menus="$menus -glu"
      if [ -n "$menus" ]; then
        opts="$opts$menus"
        # the rounds write the same files again and again
        GMX_MAXBACKUP=-1
        export GMX_MAXBACKUP
        capAnswers "$gmx" pdb2gmx -f "$pdb" -ff "$FF" -water "$WATER" $opts \
            -o step1.gro -p topol.top -i posre.itp || @@FAIL@@
        prepIn=prep.answers
      fi
'''
    return (text.replace('@@CAPS@@', '|'.join(NAMES)).replace('@@STRAND@@', STRAND_LINE)
            .replace('@@OUT@@', out).replace('@@FAIL@@', fail))


def shell_check():
    """The same for gromacs.remotecheck, which has no output file: it says what is wrong itself."""
    return (awk_file() + shell_functions('prep.said') + ': > prep.said\n' +
            shell_menus('prep.said', '{ echo "Fatal error:"; tail -n 1 prep.said; exit 1; }'))
