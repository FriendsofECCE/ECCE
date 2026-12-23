---
type: pitfall
title: "A bond stub (Nub) is an atom of the fragment: its ball and style must be set apart (#506)"
area: wx-viewer
paths: [src/viz/sgcommands/CSRadiiCmd.C, src/viz/sgcommands/AtomEditCmd.C, src/viz/sgcommands/SGFragment.C, src/tdat/chemistry/FragUtil.C, src/apps/builder/StructLib.C, tests/apps/builder_nub_ball_test.py]
issues: [506]
---
- `Nub` has a van der Waals radius of 0.36 A (`AtomicOxidationStates`; the 1.2
  in `AtomicElements` is the bonding tolerance), as large as a ball-and-stick
  atom. It also ranks the atoms of a torsion, so leave it; `CSRadiiCmd` gives
  the CPK ball its own radius. Fill `ChemRadii` through that command only.
- New atoms take the fragment's main style. A stub takes the style of its atom
  (`SGFragment::addAtom(atom, parent)`): a new shape replaces the stubs, and in
  the main style they could be CPK on a ball-and-stick atom.
- Stubs are created at half the covalent radius, inside a CPK atom;
  `SGContainer::fixAllNubs` moves them to the surface. Call it after creating any.
- Builder script `stubs` prints each stub's atom, ball radius, length and styles.
