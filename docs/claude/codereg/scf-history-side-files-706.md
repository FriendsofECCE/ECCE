---
type: map
title: "SCF iterations per step: side files in the job store's parse directory (#706)"
area: codereg
paths: [scripts/parsers/nwchem_parse.py, scripts/parsers/qe.scfhist, scripts/parsers/orca.scfhist, scripts/parsers/nwchem.desc, scripts/parsers/gaussian-16.energy, scripts/parsers/gaussian-16.desc, tests/parsers/scf_history_test.py]
issues: [706]
---
SCFITERVEC and SCFCONVVEC are appended once per SCF or step; the counts of a
step are not on one line, so two readers hand state on:

- NWChem prints no total. `nwchem.scalar` adds one byte to `parseScf` per
  DELTAE (DFT) or DEWVEC (Hartree-Fock) block; `nwchem.te` takes the file size
  at the gradient's total energy. Only those two keys count: the Coulomb and
  exchange energies carry the same ` dft%` tag.
- A failed NWChem SCF has no gradient. `nwchem.scffailed` reads the first
  `failed` line; the callers repeat the word, only `(dft|scf)%end%exit` counts.
- Gaussian prints "Convergence criterion not met." before `SCF Done`;
  `gaussian-16.scfnotmet` leaves `g16ScfNotMet` for `gaussian-16.energy`.
- A step is a frame of the trace. QE's first SCF of a relaxation is of the
  start structure, no frame: `qe.scfhist` leaves it out (`qeStash.SCFSTART`).
  ORCA's NEB-TS prints SCFs with no structure: `orca.scfhist` counts one only
  while `orcaTraceStep` (orca.energy's TEVEC gate) exists.
