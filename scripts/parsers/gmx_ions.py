"""Force-field ion names shared by gromacs.launchpp and gensub."""
import re

FAMILIES = [
    {'re': '^amber', 'ions': dict((el, el) for el in 'NA CL K CA MG ZN LI RB CS'.split())},
    {'re': '^oplsaa', 'ions': dict((el, el) for el in 'NA CL K CA MG LI RB CS F BR'.split())},
    {'re': '^charmm', 'ions': {'NA': 'SOD', 'CL': 'CLA', 'K': 'POT', 'CA': 'CAL',
                             'CS': 'CES', 'MG': 'MG'}},
    {'re': '^gromos54a7', 'ions': {'NA': 'NA', 'CL': 'CL'}},
    {'re': '^gromos', 'ions': dict((el, el) for el in 'NA CL CA MG ZN CU'.split())},
]



def ions(ff):
    ff = re.sub(r'\.ff$', '', ff, flags=re.ASCII)
    return next((f['ions'] for f in FAMILIES if re.search(f['re'], ff, re.ASCII)), {})


def rewrite(text, ff):
    ion = {el.encode('ascii'): name.encode('ascii') for el, name in ions(ff).items()}
    # PDB columns and case folding follow the original byte-oriented reader.
    lines = text.encode('utf-8', 'surrogateescape').split(b'\n')
    count, keys, part = {}, [], 0       # two chains with one name can share a number
    for line in lines:
        keys.append((part, line[17:27]))
        if line.startswith((b'ATOM  ', b'HETATM')):
            count[keys[-1]] = count.get(keys[-1], 0) + 1
        elif line.startswith((b'TER', b'END')):
            part += 1
    notes = []
    for i, line in enumerate(lines):
        if not line.startswith((b'ATOM  ', b'HETATM')) or count[keys[i]] != 1:
            continue
        res = line[17:20].strip(b" \t\n\r\f\v")
        el = line[76:78].strip(b" \t\n\r\f\v").upper()
        name = ion.get(el)
        if name is None or res not in (b'', b'UNK', name):
            continue
        atom = name.ljust(4) if len(el) > 1 else b' ' + name.ljust(3)
        lines[i] = line[:12] + atom + line[16:17] + name.ljust(3) + line[20:]
        if res != name:
            notes.append('{}: residue {} -> {}'.format(
                el.decode('ascii'), (res or b'(none)').decode('ascii'), name.decode('ascii')))
    return b'\n'.join(lines).decode('utf-8', 'surrogateescape'), notes


def awk_program():
    setup = []
    for family in FAMILIES:
        if '/' in family['re']:
            raise ValueError("GmxIons: '/' in a pattern")
        setup.append('  if (!done && ff ~ /{}/) {{ done = 1\n'.format(family['re']))
        for element, name in sorted(family['ions'].items()):
            setup.append('    ion["{}"] = "{}"\n'.format(element, name))
        setup.append('  }\n')
    return r"""function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s }
BEGIN {
  sub(/\.ff$/, "", ff)
@@SETUP@@}
{ line[NR] = $0; key[NR] = np + 0 " " substr($0, 18, 10) }
/^(TER|END)/ { np++ }
/^(ATOM  |HETATM)/ { count[key[NR]]++ }
END {
  for (i = 1; i <= NR; i++) {
    l = line[i]
    if (l ~ /^(ATOM  |HETATM)/ && count[key[i]] == 1) {
      res = trim(substr(l, 18, 3))
      el = toupper(trim(length(l) > 76 ? substr(l, 77, 2) : ""))
      if (el in ion && (res == "" || res == "UNK" || res == ion[el])) {
        nm = ion[el]
        an = (length(el) > 1) ? sprintf("%-4s", nm) : sprintf(" %-3s", nm)
        l = substr(l, 1, 12) an substr(l, 17, 1) sprintf("%-3s", nm) substr(l, 21)
        if (res != nm) print "ECCE-PREPARE ion " el ": residue " (res == "" ? "(none)" : res) " -> " nm > "/dev/stderr"
      }
    }
    print l
  }
}
""".replace('@@SETUP@@', ''.join(setup), 1)
