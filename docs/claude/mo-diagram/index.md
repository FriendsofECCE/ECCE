---
type: index
title: "The MO correlation diagram (#132)"
area: mo-diagram
---
# The MO correlation diagram (#132)

Split out of CLAUDE.md 2026-10-04.

Runs `SymmetryOps::find()` (autosym — **reorients and symmetrises**) →
`MoFragments` (shells out to `symops`) → `CharacterTable::reduce()` →
`MoDiagram::{classify, connect, placeFragments}` → `MoDiagramCanvas`.
Two callers build the model and must stay in step:
`MoDiagramPanel::build()` (from a calculation) and
`include/tdat/MoSpec.H` (from a spec file, used by the offline tools).

A **standalone diagram program is planned as a separate Python
project, not part of ECCE** (Andy's call, 2026-09-24). A C++ one was
built and removed; `tools/modiagram/fromxyz.py` (XYZ → autosym →
MOPAC → spec) is the bridge it would reuse.

## Entries

- [Atomic Aufbau needs the basis's polarization shells](atomic-aufbau-needs-the-full-angular-table.md)

### The MO correlation diagram (#132)

- [Start from the AO composition, not symmetry machinery](start-from-the-ao-composition-not-symmetry.md)
- [A fragment must be a union of orbits](a-fragment-must-be-a-union-of.md)
- [A complex is classified by its coordination skeleton, not the molecule](a-complex-is-classified-by-its-coordination.md)
- [connect() runs BEFORE placeFragments()](connect-runs-before-placefragments.md)
- [Look at `tools/modiagram/render`'s output before believing any layout claim](look-at-tools-modiagram-renders-output-before.md)
- [Without `symops` every fragment column is empty and no line is drawn](empty-and-no-line-is-drawn.md)
- [A fragment column is not sorted by energy](not-sorted-by-energy.md)
- [Close levels: the labels move, the levels do not, and no name goes without a sign (#542)](close-levels-the-labels-move-not-the-levels.md)
- [Columns are opened out vertically for legibility, never sideways](fragment-columns-may-be-opened-out-for.md)
- [MO composition: MoAoBasis, Mulliken by default (#161)](mo-composition-is-moaobasis-mulliken-by-default.md)
- [An atom's shell with a non-bonding orbital is drawn at that orbital (#140)](a-shell-with-a-non-bonding-orbital-is-drawn-at-it.md)
- [Compare irrep labels with canonicalIrrep(), never toupper()](a-cs-label-is-written-a-double-quote.md)
- [Complex-conjugate irrep pairs are ONE real row flagged `separable:`](conjugate-irrep-pairs-are-one-separable-row.md)
- [Hover and click text come from the MOs panel's own code; headings are measured, not placed (#132)](tooltip-composition-and-measured-headings.md)
- [The text under the diagram has three tiers (#301)](the-text-under-the-diagram-has-three-tiers.md)
- [A homonuclear diatomic is classified by phase, not energy](a-homonuclear-diatomic-is-classified-by-phase.md)
- [A spherical-only code on a Cartesian-flagged basis: columns unpermuted, no labels](a-spherical-only-code-on-a-cartesian-flagged-basis.md)
- [Fragment-orbital analysis from real fragment calculations (#201)](fragment-orbital-analysis-from-fragment-calculations.md)
- [Fragment-orbital interaction diagram (#201 step 3)](fragment-orbital-interaction-diagram-201.md)
- [Fragment orbitals from extended Hueckel, and the MO composition in them (#301)](fragment-orbitals-from-eht.md)
- [EHTParameters: Alvarez 1993 via YAeHMOP (BSD), what was checked and what disagrees](eht-parameters-and-licence.md)
- [The fragment-orbital diagram in the MO Diagram panel (#301, route B stage 2)](fragment-orbital-diagram.md)
- [An atom pick chooses the MO diagram (#301)](an-atom-pick-chooses-the-diagram.md)
- [A single non-metal atom pick can be the centre of the fragment-orbital diagram (#301)](non-metal-centre-fragment-orbital-diagram.md)
- [ORCA prints orbital energies to 1e-5, so a degenerate set is not 1e-5 tight (#301)](degenerate-pairs-from-orca-differ-by-its-print-step.md)
- [The beta electrons of a merged level are matched by irrep: both spins must be spelled and labelled alike (#301)](open-shell-beta-match-needs-the-same-labelled-orbitals.md)
- [One pair rule for every construction](one-pair-rule-in-every-construction.md)
- [The model-first MO diagram: EHT for every column, the calculation as its own column (#301)](model-first-diagram.md)
- ["pi system only" goes through the model diagram, as a subset of it](pi-only-through-the-model-diagram.md)
- [Labels in a pick's subgroup: a degenerate level is split by projection, and the code's own labels cannot check them](labels-in-a-subgroup-split-degenerate-levels.md)
- [A fragment level can hold two irreps: its label names every one (#1582)](a-fragment-level-can-hold-two-irreps.md)
- [Correlation lines end at the label column's edge; a leader carries them on to the bar (#745)](links-reach-the-bar-through-the-label.md)
- [Construction labels: * is the sign of the overlap population, not the order of the levels (#828)](construction-labels-follow-the-overlap-population.md)
- [One calculated MO per model level; a merged C1 level keeps its first MO's number (#1595)](one-calculated-mo-per-model-level.md)
- [The energy axis has a minimum span; fitted to its levels it magnifies any splitting (#1126)](the-axis-has-a-minimum-span.md)
- [MOPAC gets the level diagram only: no composition, its own labels, looser degeneracy tolerance (#911)](mopac-gets-the-level-diagram-only.md)
- [Orbitals read in another code's order of d and f look normal and integrate to the wrong number of electrons (#801)](deformation-density-checks-the-norm-of-the-orbitals.md)
- [The export draws the calculation column the window shows; p_modelOnly drops only the hint lines (#1600)](the-export-draws-the-calculation-column.md)
