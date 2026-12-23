---
type: map
title: "Clean on a transition metal: ligands are turned apart before UFF runs, and UFF's angles at the metal are replaced"
area: wx-viewer
paths: [src/tdat/ffield/MetalClean.C, include/tdat/MetalClean.H, src/tdat/ffield/ForceField.C, src/tdat/ffield/NonBond.C, tests/metal_bonds/crowded_clean_test.C]
issues: [305, 325]
---
`ForceField` makes a `MetalClean` when a transition metal has two or more bonds
of order >= 1; without one nothing changes, to the last digit. It then

1. turns ligands about single bonds up to three bonds from the metal
   (`untangle`), only when atoms collide, at most 600 atoms;
2. drops UFF's angles centred on the metal and holds the nearest regular
   polyhedron (or the drawn angles). UFF has one angle per element, so a
   tetrahedral Pd(0) was pulled towards a square. Not with a pi ligand (order
   0.5) on the same metal: those keep UFF's angles;
3. makes the Lennard-Jones wall a straight line below 0.65 of the contact
   distance (`NonBond::softCore`).

Traps: a bond through a phenyl ring is a minimum of an atom-atom repulsion, so
ring centres are repulsion sites too. The plain 12-6 wall at 0.5 Å either
stopped the line search at once (nothing moved) or threw a ligand 400 Å away.
`moveOverLappingAtoms` builds its cells from the molecule, not from the
coordinates it is given, so write turned coordinates back before calling it.
