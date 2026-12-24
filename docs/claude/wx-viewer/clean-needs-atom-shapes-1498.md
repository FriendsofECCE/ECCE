---
type: pitfall
title: "UFF types atoms from TAtm::shape(), which SMILES molecules do not have: ForceField completes the shapes first"
area: wx-viewer
paths: [src/tdat/ffield/ForceField.C, src/tdat/ffield/UFFParams.C, src/tdat/ffield/Torsions.C, tests/tdat/clean_double_bond_test.C]
issues: [1498]
---
Only the file readers and Generate Bonds call `Fragment::generateShapes()`.
An atom added from SMILES has the shape `lone`; UFF then takes every C as
sp3 and `Torsions` gives no term at all, so a ring C=C turned to 60 degrees
although its bond order was 2 and the structure as built was planar.
`completeShapes` in `ForceField.C` fills in missing shapes, and corrects a
carbon whose neighbours changed, before the terms are set up; shapes chosen
for a metal are kept. A two-coordinate N with a multiple bond is `bent`: it
is typed N_2/N_R and counts as sp2 for torsions.
