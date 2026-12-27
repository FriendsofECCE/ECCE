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
  two vectors the same length. The converged call prints "final structure", not "next iteration".
- `TE` and the three energy keys come from different scripts because the first name of a `.desc` entry
  picks the script and a script only sees the matched line.
- The echo of the input in the output indents modules inside `>>> DO WHILE`, which `openmolcas.expt` allows for.
- 25.02 accepted every input syntax ai.openmolcas writes (`Coord` block, `UHF`/`Spin`, RASSCF `CiRoot`,
  CASPT2 `Multistate`/`XMultistate`/`NoMulti`, `IPEA`, `Imaginary`, `>>> EXPORT MOLCAS_MEM`, the DO WHILE loop).
