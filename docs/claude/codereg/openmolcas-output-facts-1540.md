---
type: pitfall
title: "OpenMolcas output: the ':: ' lines are the results; a geometry optimisation reprints its tables"
area: codereg
paths: ["packs/OpenMolcas/parsers/openmolcas.desc", "packs/OpenMolcas/parsers/openmolcas.results", "tests/packs/openmolcas_pack_test.py"]
issues: [1540]
---
- Results are the lines that start with `::` (SCF, RASSCF, CASPT2 energies). A CASPT2 run prints `CASPT2 Root`
  and then `MS-CASPT2 Root` (or only `XMS-CASPT2 Root`), so the last matching line is the best energy.
- SLAPAF prints the whole "Energy Statistics" table at every step, so the last row of each print is the
  new step. The geometry printed in the same call is the *next* one, so step k+1's energy belongs to
  geometry k; the starting geometry has no entry in `GEOMTRACE`, and `TEVEC` skips step 1 to keep the
  two vectors the same length. The converged call prints "final structure", not "next iteration": it is
  the last frame, with the energy &LAST_ENERGY computes there (the TE); that energy block comes later,
  so the frame leaves `molcasFinalFrame` in the parse directory for it.
- `TE` and the three energy keys come from different scripts because the first name of a `.desc` entry
  picks the script and a script only sees the matched line.
- The echo of the input in the output indents modules inside `>>> DO WHILE`, which `openmolcas.expt` allows for.
- 25.02 accepted every input syntax ai.openmolcas writes (`Coord` block, `UHF`/`Spin`, RASSCF `CiRoot`,
  CASPT2 `Multistate`/`XMultistate`/`NoMulti`, `IPEA`, `Imaginary`, `>>> EXPORT MOLCAS_MEM`, the DO WHILE loop).
- RASSI (spectrum): `&RASSI` with no keywords reads the RASSCF JobIph. For CASPT2, `>>> COPY $Project.JobMix JOB001`
  plus `EJob` gives RASSI the SS, MS or XMS energies (checked: its `::  RASSI State` lines equal the CASPT2 ones);
  25.02 then warns "EJOB used when HEFF is available", harmless for MS/XMS (their states diagonalise Heff) and
  what SS means. The "Dipole transition strengths" table omits pairs with f < 1e-5, and the SF table is in
  order of energy, numbered in input order. The module's banner `&RASSI` is indented; the input echo's is not.
