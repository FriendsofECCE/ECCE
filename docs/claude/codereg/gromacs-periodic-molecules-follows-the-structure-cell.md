---
type: pitfall
title: "GROMACS periodic-molecules: a tri-state in the Interaction model, on by default only for a molecule bonded across the cell, resolved when the editor opens the task"
area: codereg
paths: [include/tdat/InteractionModel.H, src/dsm/xml/NWChemMDModelXMLizer.C, src/wxgui/mdtools/MDEdBase.C, src/wxgui/mdtools/InteractionPanel.C, src/tdat/chemistry/FragmentSummary.C, scripts/parsers/md.gmxtask, scripts/parsers/ai.gromacs, src/dsm/chemistry/GromacsStructure.C]
issues: [262, 564, 1488]
---
`<PeriodicMolecules>` in the model's `<Interaction>` is -1 (unchosen, not
written), 0 or 1. `md.gmxtask` has no structure, so it cannot decide a
default: `MDEdBase` sets the unchosen value from
`FragmentSummary::bondedAcrossCell()` (a molecule in the task's PDB that runs
through the cell wall and meets itself, found by `scanPDB`) right after `getTaskModel`, before the input file is
generated. A task whose model is written without the GROMACS editor having
opened it keeps `periodic-molecules` off.

A cell alone is not enough: until 2026-12 it was, and every protein or liquid
in its box got `periodic-molecules = yes` and with it a mineral's
compressibility (2e-6 instead of 4.5e-5 per bar), so its density hardly
relaxed. Studies saved before that keep the stored 1; the message area warns.

`<PeriodicMoleculesByProgram>1` beside it marks a 1 taken from the structure:
`InteractionModel::followStructure` changes that and the unchosen value, never
the user's. Launch takes the stored .mdp as it is, so
`MDEdBase::updatePeriodicInput` rewrites one with the other setting, but only
if it equals what the generator writes (else it was edited by hand).

The bonds are distances (2.45 A), not the topology's: beads and NaCl (2.8 A)
count as not endless. Water, D, virtual sites, further models and alternate
locations are left out, and Li/Na/K where there is water or carbon. Mineral
PDBs run names such as Fet2 into column 17, so only capitals there are
alternate locations.

`ai.gromacs` writes `periodic-molecules = yes` or nothing (the GROMACS
default is no). The checkbox is hand-added to `InteractionPanelGUI.C`, not
in the `.pjd`, and shown only by `applyGromacsProfile`.
