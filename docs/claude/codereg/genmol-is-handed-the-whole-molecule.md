---
type: pitfall
title: "genmol is handed the whole molecule after the Builder's Find"
area: codereg
paths: ["src/apps/symmetry/dosymops.f", "src/apps/symmetry/genmol.f", "src/viz/sgcommands/FindSymmetryCmd.C", "src/tdat/chemistry/Fragment.C", "src/apps/calced/CalcEd.C", "src/apps/calced/ESInputController.C"]
issues: [1541, 1542]
---
**Symmetry > Find sets `Fragment::useSymmetry(true)` on the whole molecule,
not on its symmetry-unique atoms.** The Calculation Editor (and the input
writer's `NumElectrons`) then run `Fragment::generateFullMolecule()`, i.e.
genmol, on every atom. genmol must therefore return a molecule that is
already complete unchanged.

It did not: in `dosymops.f` the "is this atom already present" test had an
empty body, so each atom's images were added again. Water came back as
H4O (5 atoms, 12 electrons), methane as 17 atoms, benzene as 72, in every
release from the PNNL base to 9.0.0-alpha.8. The test now skips an atom
already generated from an earlier one; from an irreducible set the result
is unchanged. Only for molecules (`itype` 0): genmollat shares
`dosymops.f`, works in fractional coordinates, and the Builder's lattice
tools (Generate, supercells, folding; `tests/apps/pbc_edit_test.py`,
`nmode_edit_test.py`) lost atoms when the skip applied there too.

Tests: `tests/symmetry/run_tests.py` (`checkGenmol`: full and irreducible
input for water, methane, benzene) and `tests/apps/symmetry_find_test.py`
(the real Builder Find and Calculation Editor).

genmol only knows the standard position, so a whole molecule that was moved,
turned or edited still came back with extra atoms. The shape cannot
tell a whole molecule from the part that Find Irreducible leaves (planar parts
have Cs of their own, OH has C2v), so it is stored: `Fragment::drawn()`, the
`drawn_atoms` entry of the MVM file. `SymmetryOps::findIrreducible()` sets
`UNIQUE_PART`; `clear()`, Gen. Molecule, Find, C1, and atoms added in the
Builder make it `WHOLE`. Do not add shape rules to `generateFullMolecule()`.

- Part: expanded, in the standard position only. A part that was moved still
  expands wrongly.
- Whole: never gets atoms. Its group stands if genmol adds nothing or if
  `groupContains()` finds it in the group of the drawn atoms, else C1.
- `UNKNOWN`, a file without the entry: a part only if the drawn atoms lack the
  group and the images are bonded to them without lying on them. This misses
  parts that have the group themselves (O and H of water, N and H of ammonia,
  planar Cs parts), which are whole with a sentence that gives the number of
  atoms, and parts not bonded to their images, which become C1.

Tests: `tests/pointgroup/expansion_test.C`, `pointgroup_commands_test.C`.

**The expansion never reaches the input's coordinates.** `DeckWriter` writes
the stored structure; only the formula, the electron count, the spin and the
orbital counts (`NumElectrons`, `NumOccupiedOrbs`, ...) come from the
expanded one. So `DeckWriter::refusesReduced()` gives a symmetry-unique part
no input and the editor calls it not ready (#1542). Expanding inside
`DeckWriter` would not do: geometry steps, normal modes and charges are read
back by atom index onto the stored structure, and the images genmol makes have
no names, residues, isotopes or basis sets of their own.
