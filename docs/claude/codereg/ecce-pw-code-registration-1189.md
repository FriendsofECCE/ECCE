---
type: map
title: "ECCE-PW as a code: settings, cutoffs from the elements, band path from the lattice, a pack that comes with ECCE (#1189)"
area: codereg
paths: ["packs/ECCE-PW/pack.txt", "packs/ECCE-PW/resource.xml", "data/client/cap/ECCE-PW.edml", "scripts/parsers/ai.eccepw", "scripts/parsers/eccepw.desc", "scripts/parsers/eccepw.parse", "scripts/parsers/ECCE-PW.expt", "scripts/parsers/pw_lattice.py", "scripts/parsers/eccepw_job.py", "scripts/codereg/eccepwtheory.dlg", "scripts/codereg/eccepwruntype.dlg", "tools/packs/build_pack.py", "src/dsm/xml/JCode.C", "tests/pw/ecce_input_test.py"]
issues: [1032, 1189]
---
- **Offered** as a pack that comes with ECCE. With the CMake switch of `offer
  ECCE_OFFER_PW` in `pack.txt` off (as with `ECCE_BUILD_QM=OFF`) the pack
  (`--without`), the program and `third_party/pseudodojo` stay out.
- **No `<ListPlace list="preferences">`**, as for ECCE-MD: a choice stored before
  the record `Codes.Offered` would then hide the code. Both show unasked because
  `CodeChoice::registeredCode` asks `RefMachine::bundledCode`, not for a path.
- **Dialogs only as .dlg**: the `.edml` names `x.dlg`, and `JCode.C` then runs
  `ecce-dialog` whatever `ECCE_NATIVE_DIALOGS` says. There is no Python form.
- **Keys**: `ES.*.PW.*` where the meaning is that of Quantum ESPRESSO, so a
  calculation keeps them when its code is changed; `ES.*.ECCEPW.*` otherwise.
- **Elements, valence electrons and cutoffs** are a table in `ai.eccepw`; the test
  compares the first two with the files. The cutoff is that of the element that
  needs most (PseudoDojo hints, Hartree there, Ry in the input).
- **Pseudopotentials** are copied beside the input by the job (`eccepw_job.py`),
  so the input holds no path; `ECCE_PSEUDODOJO` names another folder.
- **Refused**: other elements, no lattice, a charge, multiplicity above 2, an odd
  number of electrons without smearing. A doublet with smearing passes: ECCE
  sets it for every odd cell. Fe and Ni are calculated non-magnetic; a comment
  in the input says so.
- **Band path**: cubic lattices are recognised in any primitive cell; tetragonal,
  orthorhombic and hexagonal ones only from a primitive cell along the axes.
  Others need a typed path. Of a supercell it is the path of the supercell.
- **Results**: `eccepw.desc`, one script `eccepw.parse`. The program prints the
  version of the ECCE it is built with (`data/client/config/Version`): `VERSION`. Keys are those of
  Quantum ESPRESSO; new ones, in eV: `EFERMI`, `BANDGAP` (on the path; `HLGAP` is
  the gap at the k-points of the SCF), `KPOINTS`, `KEIGEN`, `BANDPATH`, `BANDS`, `DOS` (energy, states per eV, states below; #1188).
  The Band Structure panel draws bands and DOS.
- **ECCE has no reduction to the primitive cell**: a crystal generated from a space group is
  the conventional cell, so its bands are folded and slow (Si8 over a minute, Si2 seconds).
- **Rejected relaxation steps are no frames**: the last frame becomes the
  structure of the calculation. After `relax cell`, `TE` belongs to the final
  calculation with fresh plane waves and differs from the last `TEVEC`.
- **Import**: `ECCE-PW.expt` reads only the output, which repeats the setup. The
  line `EditorFields` in its `.param` names the editor's keys with their types;
  `DavCalculation::processImportParameters` keeps those, so a code pack needs no
  entry in the table there (without it such keys are dropped silently). Not
  recoverable: the maximum of steps, a k-point list, a path with unequal lines.
- **Input checker**: `eccepw_check.py` (called by `verifyinput` by its name); its keywords are compared with `src/pw/input.cpp` by the test, its elements are those of `eccepw_tables.py`, which `ai.eccepw` reads too (`ai.eccepw` is no importable module).
