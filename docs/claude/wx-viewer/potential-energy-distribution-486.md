---
type: map
title: "`VibPed` (wx-free) gives the potential energy distribution of the modes from the Hessian; it refuses with a sentence rather than give a table from an incomplete set (#486)"
area: wx-viewer
section: "wxWidgets 3.2/GTK3, the 3D viewer, and C++ pitfalls"
paths: ["include/tdat/VibPed.H", "src/tdat/chemistry/VibPed.C", "tests/modecomp/ped_test.py"]
issues: [486]
---
The coordinates come from rules per centre, ring and bond that count to
3N-6; `compute` then checks the rank of G and compares the frequencies with
those of the Cartesian Hessian (0.1 cm-1) in every call. A new rule (five or
six ligands, cages) must keep the count: 2n-3 bends for a centre with n
ligands, one fewer for each ring through it, n-3 deformations and n-3
torsions per ring.

- Do not choose "the first atom": start atoms and ligand order go through
  `canonical()`, or the percentages depend on the atom numbering.
- Coordinates with the same name are one row. How two rocks of a CH3 share a
  degenerate mode is arbitrary, their sum is not.
- The shares are the diagonal terms, so they need not add up to 100; the rest
  is `cross`. Do not renormalise it away.
