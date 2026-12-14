---
type: pitfall
title: "Docking set-up stored the receptor with no bonds at all, and nothing downstream puts them back: the Builder drew 4,673 protein atoms as bare crosses"
area: codereg
paths:
  - src/apps/organizer/DockSetupDialog.C
  - src/dsm/edsiimpl/DockSetupCalc.C
  - src/tdat/chemistry/DockSetup.C
  - tests/apps/dock_setup_bonds_test.py
issues: [1419]
---
`DockSetupDialog` read the receptor with `genBonds = false` and the ligand with
`true`, on the stated grounds that perceiving bonds over a whole protein would
be slow. **It is not slow.** Measured on the 4,673-atom receptor half of 1IEP:
22 ms to read it without bonds, 25 ms with them (4,617 bonds), and the stored
MVM grows from 518 KB to 608 KB. The receptor's net charge is unchanged by
bond perception, so nothing else moved.

The result was a calculation whose chemical system held 4,710 atoms and 41
bonds — the ligand's — which the Builder and the Viewer drew exactly as asked:
the ligand bonded, the protein as 4,673 bond-less crosses.

**No existing count shows this.** The bond count of the fragment, the Poses
panel's `bonds=<ligand>/<pocket>` and the atom counts of `drawn` all agree with
each other and with the scene; they only ever report the bonds that are there.
Nothing between `Fragment::restorePDB` and the scene graph regenerates bonds:
`DockSetup::combine`'s `Fragment::merge` carries bonds across, `dumpMVM`
writes `bond_list`, `restoreMVM` reads it (its `genBonds` argument generates
bond *orders*, not bonds), and `Series::structure` only overwrites
coordinates. A half stored without bonds stays without bonds for good.

This is not the pocket-view defect of `vina-box-and-poses-455.md`: there the
bonds existed and were dropped between the fragment and the ChemDisplay. Here
`drawnbonds` (new hook, `BUILDER: drawnbonds drawn=N of M`) reported 41 of 41
both before and after the fix — the scene drew everything it was given.

The shipped Vina examples cannot catch it: their structure comes from the job
driver, which reads the whole complex PDB with bond perception.
`tests/apps/dock_setup_bonds_test.py` goes through Docking set-up itself
(`docksetup`/`answer ok` in the Organizer) and checks 4,658 bonds stored and
drawn.
