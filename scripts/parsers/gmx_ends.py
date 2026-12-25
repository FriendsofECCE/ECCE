"""Atom names at free chain ends for pdb2gmx, shared by gromacs.launchpp and gensub.

pdb2gmx knows O1/O2, OT1/OT2 ... only at an end that a TER line follows; before
water, a ligand or the next chain without TER it stops.  O and OXT (H1 to H3 at
the start) are the PDB's names, which it takes everywhere and turns into the
force field's own.  The job may have no python3, so awk_program() says the same.
"""

# The protein residues of GROMACS's residuetypes.dat: a ligand is never one.
RESIDUES = ('ABU AIB ALA ARG ASN ASP ASH CYS GLN GLU GLH GLY HIS HSD HSE HSP HYP ILE LEU LSN LYS MET '
            'PHE PRO SER THR TRP TYR VAL HID HIE HIP LYP LYN CYN CYM CYX DAB ORN').split()
CAPS = ['NH2', 'NME', 'NAC', 'CT3', 'NMA']      # after the last residue; ACE before the first
LINK = 2.0          # Angstrom; C and N are not bonded farther apart
OXYGENS = [('O1', 'O'), ('OT1', 'O'), ('OC1', 'O'), ("O'", 'O'),
           ('O2', 'OXT'), ('OT2', 'OXT'), ('OT', 'OXT'), ('OC2', 'OXT'), ("O''", 'OXT')]
HYDROGENS = [(p + n, 'H' + n) for p in ('HT', 'HN') for n in '123']


def rewrite(text, keep_h):
    """The PDB text with the PDB's names at free chain ends, and a note for each end changed.

    keep_h: the file's hydrogens are used, so the names at the start matter too."""
    lines = text.encode('utf-8', 'surrogateescape').split(b'\n')
    keys, atoms, places, of, part = [], [], [], {}, 0
    for i, line in enumerate(lines):
        if line.startswith((b'ATOM  ', b'HETATM')):
            key = (part, line[17:27])
            if not keys or keys[-1] != key:
                keys.append(key)
                atoms.append(set())
                places.append({})
            atoms[-1].add(line[12:16].decode('latin-1').strip())
            places[-1][line[12:16].decode('latin-1').strip()] = line
            of[i] = len(keys) - 1
        elif line.startswith((b'TER', b'END')):
            part += 1

    def place(line):
        try:
            return [float(line[k:k + 8]) for k in (30, 38, 46)]
        except ValueError:
            return [0.0, 0.0, 0.0]

    def res(j):
        return keys[j][1][:3].decode('latin-1')

    def backbone(j):
        return {'N', 'CA', 'C'} <= atoms[j]

    def joined(j):
        """Residue j+1 goes on with the chain of residue j."""
        if j < 0 or j + 1 >= len(keys) or keys[j][0] != keys[j + 1][0] or keys[j][1][4:5] != keys[j + 1][1][4:5]:
            return False
        if (backbone(j) or res(j) == 'ACE') and (backbone(j + 1) or res(j + 1) in CAPS):
            return True
        # a residue with other names, as the chromophore of GFP, bonded to its neighbour
        if backbone(j) == backbone(j + 1):
            return False
        end, other = (places[j]['C'], j + 1) if backbone(j) else (places[j + 1]['N'], j)
        return any(0.25 < sum((a - b) ** 2 for a, b in zip(place(l), place(end))) < LINK ** 2 for l in places[other].values())

    new, notes = {}, []
    for j in range(len(keys)):
        if res(j) not in RESIDUES or not backbone(j):
            continue
        have, said = set(atoms[j]), []
        for names, spare, wanted in ((HYDROGENS, {}, keep_h and not joined(j - 1)),
                                     (OXYGENS, {'O': 'OXT', 'OXT': 'O'}, not joined(j))):
            for old, name in names if wanted else []:
                if old not in atoms[j]:
                    continue
                if name in have:
                    name = spare.get(name, name)
                if name not in have:
                    have.add(name)
                    new[j, old] = name
                    said.append(old + ' -> ' + name)
        if said:
            chain = keys[j][1][4:5].decode('latin-1').strip()
            notes.append('chain end {} {}{}: {}'.format(res(j), keys[j][1][5:].decode('latin-1').strip(),
                                                        ' chain ' + chain if chain else '', ', '.join(said)))
    for i, j in of.items():
        name = new.get((j, lines[i][12:16].decode('latin-1').strip()))
        if name:
            lines[i] = lines[i][:12] + (' ' + name.ljust(3)).encode('ascii') + lines[i][16:]
    return b'\n'.join(lines).decode('utf-8', 'surrogateescape'), notes


def awk_program():
    """Run as `awk -v keep=1 -f x.awk in.pdb`; the notes go to stderr."""
    setup = '  LINK = {}\n'.format(LINK)
    setup += '  split("{}", w, " "); for (i in w) isres[w[i]] = 1\n'.format(' '.join(RESIDUES))
    setup += '  split("{}", w, " "); for (i in w) iscap[w[i]] = 1\n'.format(' '.join(CAPS))
    for var, pairs in (('hyd', HYDROGENS), ('oxy', OXYGENS)):
        setup += '  n{0} = split("{1}", {0}, " "); split("{2}", {0}to, " ")\n'.format(
            var, ' '.join(a for a, b in pairs), ' '.join(b for a, b in pairs))
    return r"""function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s }
function backbone(j) { return ((j, "N") in has) && ((j, "CA") in has) && ((j, "C") in has) }
function joined(j) {
  if (j < 1 || j >= nr || part[j] != part[j + 1] || substr(id[j], 5, 1) != substr(id[j + 1], 5, 1)) return 0
  if ((backbone(j) || substr(id[j], 1, 3) == "ACE") && (backbone(j + 1) || (substr(id[j + 1], 1, 3) in iscap))) return 1
  if (backbone(j) == backbone(j + 1)) return 0
  return backbone(j) ? touches(at[j, "C"], j + 1) : touches(at[j + 1, "N"], j)
}
# A residue with other names, as the chromophore of GFP, bonded to its neighbour.
function touches(l, j,  i, x, y, z, d) {
  for (i = 1; i <= nl; i++) if (res[i] == j) {
    x = substr(l, 31, 8) - substr(line[i], 31, 8); y = substr(l, 39, 8) - substr(line[i], 39, 8)
    z = substr(l, 47, 8) - substr(line[i], 47, 8)
    d = x * x + y * y + z * z; if (d > 0.25 && d < LINK * LINK) return 1
  }
  return 0
}
function rename(j, old, name, spare) {
  if (!((j, old) in has)) return
  if (((j, name) in has) || ((j, name) in given)) name = spare
  if (name == "" || ((j, name) in has) || ((j, name) in given)) return
  given[j, name] = 1; to[j, old] = name
  said = said (said == "" ? "" : ", ") old " -> " name
}
BEGIN {
@@SETUP@@}
{ line[++nl] = $0 }
/^(TER|END)/ { np++ }
/^(ATOM  |HETATM)/ {
  key = substr($0, 18, 10)
  if (!nr || id[nr] != key || part[nr] != np + 0) { id[++nr] = key; part[nr] = np + 0 }
  has[nr, trim(substr($0, 13, 4))] = 1; at[nr, trim(substr($0, 13, 4))] = $0; res[nl] = nr
}
END {
  for (j = 1; j <= nr; j++) {
    r = substr(id[j], 1, 3)
    if (!(r in isres) || !backbone(j)) continue
    said = ""
    if (keep && !joined(j - 1)) for (i = 1; i <= nhyd; i++) rename(j, hyd[i], hydto[i], "")
    if (!joined(j)) for (i = 1; i <= noxy; i++) rename(j, oxy[i], oxyto[i], oxyto[i] == "O" ? "OXT" : "O")
    if (said == "") continue
    c = trim(substr(id[j], 5, 1))
    print "ECCE-PREPARE chain end " r " " trim(substr(id[j], 6)) (c == "" ? "" : " chain " c) ": " said > "/dev/stderr"
  }
  for (i = 1; i <= nl; i++) {
    l = line[i]
    if (i in res) {
      a = trim(substr(l, 13, 4))
      if ((res[i], a) in to) l = substr(l, 1, 12) sprintf(" %-3s", to[res[i], a]) substr(l, 17)
    }
    print l
  }
}
""".replace('@@SETUP@@', setup, 1)
