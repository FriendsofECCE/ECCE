---
type: pitfall
title: "A stored molecule made from an XYZ file has no residues, so the Poses panel reported 0 of 0 contacting for every shipped Docking example"
area: codereg
paths:
  - tools/examples/redo_docking.py
  - tests/launch/launchjob.C
  - src/dock/ResidueContacts.C
  - src/apps/builder/EnsemblePropertyPanel.C
  - tests/dock/examples_residues_test.py
issues: [1414]
---
The three Docking examples were created through the launch harness with
`xyz=`, which reaches `Fragment::restoreXYZ`: symbols and coordinates, no PDB
records.  `Fragment::dumpMVM` writes its `pdb_list` block only when the
fragment has residues, so the stored `Parameters/chemsys.mvm` had none, and
`ResidueContacts::ligandContacts` -- which counts contacts per residue --
could return nothing but `0 of 0`.  The panel then offered the hydrogen and
salt-bridge legends as if they were the reason, which they are not: the 4.5 A
count does not depend on hydrogens.

The setup path a user takes is not affected: `DockSetupDialog` reads a PDB
with `restorePDB`, which builds the residues, and `ChemistryTask` dumps all.
`launchjob` has had a `pdb=` setting for the same reason.

Two traps when regenerating such a molecule:

- The poses are indexed by atom order, and the pose geometry is compared with
  the stored structure atom for atom (`g.elements == p_inElements`), so a
  molecule with a different atom count silently turns the whole panel off.
- `restorePDB` keeps one alternate location (`altloc == selectAlt || altloc
  == " "`), while a molecule made from XYZ kept every one: 1E66 ships 4293
  atoms where the reader returns 4063.  `redo_docking.py structure` blanks
  column 17 before reading, so the molecule comes back atom for atom, and it
  refuses to install anything that does not.
