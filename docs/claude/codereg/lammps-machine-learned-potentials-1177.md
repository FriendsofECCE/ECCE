---
type: pitfall
title: "LAMMPS machine-learned potentials: SNAP needs its ZBL part, and what each LAMMPS can run (#1177)"
area: codereg
paths: [scripts/parsers/lammps_ml.py, scripts/parsers/lammps_job.py, scripts/parsers/ai.lammps, tools/packs/lammps_potentials.py, tests/lammps/learned_test.py, tests/lammps/snap_oracle.py]
issues: [1177]
---
- A SNAP potential fitted on top of ZBL gives plausible, wrong energies without it.
  Neither `.snapcoeff` nor `.snapparam` says so; only the `.snap` include file does.
  The list of ECCE takes it from there, a user's own needs `SnapCore`.
- `pair_style mliap` has its files in the pair_style line and only elements in
  `pair_coeff`; the job's search for potential files took the first element for a file.
- Debian 13's `lmp`: no ML package at all. conda-forge (22 Jul 2025): ML-SNAP, ML-PACE
  and ML-IAP; no `pair_style mace`. A MACE model for `mliap unified` needs mace-torch
  in LAMMPS' own Python, and KOKKOS; not run.
- LAMMPS and `snap_oracle.py` (explicit polynomials, no recursion) agree to 1e-6 eV
  for Mo, W-Be with ZBL and Ta. ACE has no independent reading.
- What Kebnekaise's module has is not known.
