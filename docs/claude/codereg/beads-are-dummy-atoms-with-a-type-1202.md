---
type: map
title: "Beads (#1202): X, number 0 and a type number; isDummy() instead of symbol == \"X\"; their bonds survive deleteAllBonds"
area: codereg
paths: [include/tdat/BeadTypes.H, src/tdat/chemistry/BeadTypes.C, include/tdat/TAtm.H, include/tdat/Fragment.H, src/tdat/chemistry/Fragment.C, src/tdat/chemistry/SymmetryOps.C, tests/beads/beads_data_test.C, tests/beads/beads_commands_test.C]
issues: [1202]
---
- A bead is a `TAtm` with symbol `X`, atomic number 0 and `bead()` != 0. Code
  that skips `X` to leave out what is no element is right for beads as it is.
  **Code that acts on the user's dummy atoms asks `isDummy()`**: with the symbol
  alone, Remove Ghosts would delete a whole melt and a trace step would count
  its atoms as missing. A nub has a number of its own (the last of the periodic
  table) and is never mistaken for either.
- Setting a symbol or an atomic number makes a bead an atom again, so a copy
  sets the bead last (`shallowCopy`).
- `deleteAllBonds()` keeps the bonds of beads and nubs. Some 20 places call it
  and then `addCovalentBonds()`, which finds bonds by distance and knows no
  bead. A new command that places atoms one by one tears chains apart: it goes
  through `makeMoleculesWhole` (no size limit for beads) or refuses
  (`TransformCellCmd`, `SymmetryOps`).
- A bead has no open sites. The four places that put a nub on the end of a cut
  bond (`clipFragment`, the two deletes, delete a bond) leave a bead's end bare;
  a nub would also make the structure "not ready" to run.
- A type number is good for one process. `chemsys.mvm` holds the values:
  `length_unit: sigma` before the atoms, `bead_types:` and `bead_list:` at the
  end. An older ECCE skips them and shows dummy atoms.
- `Fragment::lengthUnit()` is Angstrom or reduced. Putting two structures
  together with different units throws (`Builder::execute` shows the text and
  adds no undo step); nothing converts one into the other. Ask
  `checkLengthUnit` before taking over anything of the added part: its cell and
  name were once applied before the refusal.
- Viewer: every colour and radius is looked up by `SGFragment::getAtomIndex`,
  an atom's number or a bead's row after the elements (`beadRow`). Use it, not
  `atomicNumber()`, for any new table of colours or radii. Each type has nine
  rows, its own colour and eight for chains; a structure of one bead type is
  coloured by chain. `touchChemDisplay` finds the chains and fills the rows.
- On screen: `TAtm::shownName()` for the name, `Fragment::lengthSymbol()` for the
  unit. In the 3D view sigma is byte 0x80 of the bitmap font (`FixedPixelText.H`).
