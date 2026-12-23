---
type: map
title: "ECCE-MD as a code: what can be set up, parameters from the recognised molecules, hidden by ECCE_OFFER_MD (#1181)"
area: codereg
paths: ["data/client/cap/ECCE-MD.edml", "scripts/parsers/ai.eccemd", "scripts/parsers/eccemd_molecules.py", "scripts/parsers/eccemd_check.py", "scripts/parsers/eccemd_job.py", "scripts/codereg/eccemdtheory.py", "scripts/codereg/eccemdruntype.py", "packs/ECCE-MD/pack.txt", "src/md/models.cpp", "src/md/input.cpp", "tests/md/ecce_input_test.py", "tests/md/ecce_code_test.py"]
issues: [1031, 1181]
---
**What a user sets up**: a box of noble gas, water, methane, ethane, propane,
methanol, Na+ and Cl-, or a mixture. One theory (`FF/BuiltIn`), run types
Molecular Dynamics and Geometry. Settings in the units of the LAMMPS dialogs:
water model, cutoff (Angstrom), tail correction, copies and density (g/cm^3);
ensemble, K, bar, fs, steps, output intervals, seed. Thermostat and barostat
times, Ewald accuracy and the minimiser are the engine's defaults, not shown.

- **The structure**: with a cell it is the box, as it stands. Without one it is
  the content that `fill` repeats `Copies` times in a cube of the given density.
- **Parameters follow from the molecules**, found from distances (covalent
  radii, through the cell faces) and named by formula. A molecule or element
  without parameters is an error that names it. Na and Cl not bonded to
  anything are ions.
- **Refused by the generator**, so before launch: a cell that is not
  rectangular along x, y, z; an edge below twice the cutoff; ions with SPC/Fw
  water; SPC/Fw above 1 fs; one molecule alone in a cell; a rigid molecule more
  than 10% out of shape (the engine would stop); more than 20000 sites.
  **Warned** by the Input Checker: a net charge.
- **NVE always uses the shifted potential**; the tail correction would make the
  energy jump at the cutoff. A dynamics run minimises first.
- **Stages** come from `md_stages.py` with other defaults, filled in by
  `read_stages`: both on, `EquilibrationSteps` 0 = a fifth of `Steps` (a .dlg
  cannot calculate). `mdanalysis --eccemd` takes the start of production from the
  input; `eccemd.prodstart` from the header of the output; `ecce-gmxanalysis` `rdf`
  and `density`, and the averages (not the curve) of ECCE-MD `energy` (`production()`) from that header, for LAMMPS from the stage line.
- **Sites are not atoms.** Methane is one site and ethane two, and `atoms`
  blocks are sorted by kind, so the trajectory has neither the atoms nor the
  order of the calculation's structure; with `fill` it has other molecules too.
- **Constant pressure for a dilute gas is slow**: the barostat's pace is set by
  the compressibility of water, and the relaxation time grows with the true one.
- **Numbers kept twice**: masses, charges, rigid lengths and keywords are also in
  Python; `eccemd_input` compares them with `models.cpp` and `input.cpp`.
- **Bundled** like ECCE-QM (`RefMachine::bundledCode()`), but the job step is
  `eccemd_job.py`, which gensub finds by name; no method in gensub.
- **Hidden**: a pack (`packs/ECCE-MD`) behind `offer ECCE_OFFER_MD`, as ECCE-PW;
  the program itself is always installed. A new file must match the patterns in
  `pack.txt` (`eccemd_code` lists them). `md_stages.py`, `md_structure.py` and
  `gromacs.md` are shared and stay in the install, in no pack. To offer it for
  good: name in `packs/preinstalled.txt`, `offer` line out, the
  `<CodeEntry noWorkflow= noPreferences=>` replaced by a label, colour and text.
