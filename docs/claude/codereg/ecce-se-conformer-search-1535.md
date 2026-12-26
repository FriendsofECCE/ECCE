---
type: map
title: "ECCE-SE's conformer search: torsion starts, one thread per start, and what makes two structures one conformer"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/xtb/conformers.cpp", "src/xtb/run.cpp", "scripts/parsers/eccese.desc", "scripts/parsers/ecceqm.parse", "scripts/codereg/ecceseruntype.dlg", "tests/xtb/ecce_code_test.py"]
issues: [1535, 1520, 1534]
---
`runtype conformers` of `ecce-se`, run type `Conformer Search` (the exact name the
Conformers panel and the Workflow panel know from CREST). Written from textbook
ideas; never read CREST, xtb or RDKit source for it.

* **Every optimisation runs on one thread**, also the single first one, which goes
  through the same parallel loop. Sums over threads differ in the last digits, and
  an optimiser on a flat surface turns that into another path.
* **Starts are moved by up to 0.02 angstrom.** A symmetric start has no force out
  of its symmetry and would end on a saddle point.
* **Aryl ethers and esters start at 90 degrees too.** With 0 and 180 only, all but
  5 starts of aspirin clash and its lowest conformer is missed.
* **Equal** means energy, rotational constants and RMSD over exchanges of like
  atoms (`matchRmsd`): three atoms place one structure on the other, the rest
  follows. Without the exchanges each turned methyl or phenyl is a new conformer.
* **Mirror images are one conformer** and `mirror_images 2` gives the pair its
  weight; a chiral molecule has 1. A stereocentre alone does not decide it: meso
  compounds have them and still get 2 (`chiral()` compares the molecule with its image).
* **CONFREL is kcal/mol** as for CREST (`ecce_ensemble.py` counts on it); the input,
  the dialog and the table are kJ/mol.
* The bonds are read from the relaxed structure, not the drawn one: a zwitterion
  loses its proton in the gas phase, and the search then uses the new bonds.
