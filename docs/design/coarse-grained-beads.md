# Beads in the data model, Builder and Viewer (#1202): plan

A coarse-grained structure is made of beads, not elements. The first use is the
bead-spring melt (#1207), which runs today but is not drawn. Martini uses the
same parts later; nothing here depends on how that is decided.

## What a bead is

**A bead is a dummy atom with a bead type.** It keeps symbol `X` and atomic
number 0, and `TAtm` gets one more value, an index into a table of bead types
(0: not a bead). A type has a name of any length, a radius, a colour, a mass.

Everything that counts electrons or elements already leaves `X` out: formula,
basis sets, electron count, symmetry tags, CIF, bonds found by distance. Code
that knows nothing of beads therefore treats them as dummies, which is safe.

The other way, extra rows after the last element in `TPerTab`, was rejected.
Any code we miss would take a bead for an element: with electrons and a basis.
Bead names also clash with symbols (`W` water and tungsten, `C1`, `Na`), and
`TAtm` holds only three letters of a symbol and four of an atom type.

## Lengths

A structure has a length unit: Angstrom, or **reduced** (sigma of the model).
- Coordinates are stored and drawn as they are, one unit of length as one
  Angstrom is now. A melt then looks right without scaling: bond 0.97, bead
  radius 0.5. Martini beads are in Angstrom and need nothing.
- Only labels change: measured distances, coordinate table, cell, density and
  profile panels write `sigma`, or are off where the number has no meaning.
- A reduced value never sits under a key that means Angstrom, as for `LJTEVEC`
  (#1207). The trajectory gets its own key, `BEADTRACE`, not `GEOMTRACE`: about
  15 files read `GEOMTRACE` and take it as Angstrom.

## What it touches

| Part | Change | Trap |
|---|---|---|
| `TAtm`, new `BeadTypes` | bead index; copy, compare, assign | several copy paths: `=`, copy constructor, `shallowCopy`, `AtomEditCmd` |
| `Fragment` | length unit; bonds of beads only from a file or by hand | about 20 places delete all bonds and find them again by distance (cell wrap, trace step, replicate): a bead's bonds would be gone |
| `chemsys.mvm` | sections `bead_types`, `bead_list`, `length_unit` after the bonds | copy, paste and the structure library go through this format too, so it comes first. An older ECCE skips unknown sections and shows dummies |
| Viewer (`SGFragment`, `SGContainerManager`, `PovrayCmd`) | radius and colour come from arrays indexed by atomic number; beads get rows after the elements, through `SGFragment::getAtomIndex` | code that skips atomic number 0: centre, atoms on cell faces, polyhedra |
| Readers | bead choice for `.gro`, `.pdb`, `.xyz`; new reader for LAMMPS data files | **never guessed**: today a Martini `W` in a `.gro` opens as tungsten and `P5` as phosphorus. The user says "beads" when opening; a LAMMPS data file says it with its masses and type names |
| Writers | names kept in `.gro` (5 letters) and `.pdb` (4); a longer name is refused, not cut | |
| Builder | select by type, change type, add a bead, Beads page in the element chooser | hydrogens, Clean, symmetry and electron tools are off for a structure with beads |
| Codes | "beads" capability in the EDML, like the one for dummy atoms | a code without it is not offered, with the reason |
| `packs/LAMMPS` | the run stores the chains it made, and `BEADTRACE` | the structure of the calculation is ignored by the generator today |

## Stages

Each is one branch and leaves main working. Until stage 3 no menu makes beads.

1. **Data.** Bead types, bead index, length unit, bond rule, `chemsys.mvm`.
   Test: a melt goes through save, load, copy and paste unchanged; every stored
   example is written byte for byte as before.
2. **Viewer.** Drawing, picking, labels, measured lengths, POV-Ray. Test: the
   scene script reads back radius, colour and position; a picture of a melt of
   100 x 50 beads, with the time for turning it.
3. **The melt is shown.** The LAMMPS run stores its chains and trajectory; the
   help page loses "The beads are not drawn yet". **This closes the gap in
   #1207** and is a good point to stop and look.
4. **Files.** Reading and writing `.gro`, `.pdb`, `.xyz`, LAMMPS data. Test:
   there and back without a lost name; the same file opened without the bead
   choice gives what it gives today.
5. **Builder.** Selecting, editing, adding; tools that are off; the capability
   check. Help page and AGENTS.md.

My estimate is stages 1 to 3 in about a day of work and gate time, 4 and 5 in
another. The Viewer stage is the least certain: the drawing code is old, and I
have only read it.

## To decide

1. **Colours of a melt.** By chain (neighbours are told apart) or one colour per
   bead type? Proposed: by chain where all beads have one type.
2. **Name of the unit on screen:** `sigma` or the Greek letter? Proposed: the
   letter in the Viewer, `sigma` in files.
3. Stop after stage 3 for a look, or go on to 5?

Left out: Martini force fields and mapping (#1203, #1204, #1206), solvent boxes
and membranes (#1205), analysis (#1208), beads and elements in one structure
(the data model allows it; no tool is planned).
