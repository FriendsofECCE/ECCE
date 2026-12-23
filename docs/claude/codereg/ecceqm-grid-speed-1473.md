---
type: pitfall
title: "ECCE-QM: fast DFT grid (AVX2 loops, small grid for the first cycles, CPHF in one subspace) and what it must not change"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/kernels.hpp", "src/qm/kernels_body.inc", "src/qm/kernels_avx2.cpp", "src/qm/xc.cpp", "src/qm/scf.cpp", "src/qm/grid.cpp", "src/qm/hessian.cpp", "src/qm/timing.hpp", "tests/qm/grid_speed_test.py"]
issues: [1473]
---
On lab molecules the DFT grid, not the two-electron integrals, took 80 % of an
SCF and of the second derivatives. `ECCE_QM_TIMING=1` prints the time per part;
look at it before making anything faster.

* **AVX2 only in `kernels_avx2.cpp`**, chosen at run time. That file includes no
  Eigen and no standard container: the linker keeps one copy of an inline
  function, and an AVX2 copy crashes an older processor. On arm64 and without
  AVX2 the same loops are compiled for the baseline and Eigen does the matrix
  products. `ECCE_QM_SIMD=base` takes that path on any machine. On Windows GCC
  spills AVX registers with aligned moves to an unaligned stack; the file is
  assembled with `-muse-unaligned-vector-move`.
* **A small grid carries closed-shell SCF cycles**, plus the difference to the full
  grid's potential taken once near convergence. Only a cycle evaluated on the
  full grid may end the SCF. The early cycles can choose the state: TiO ended
  5 mEh from today's solution. So open shells and elements beyond Ar always use
  the full grid, and a HOMO-LUMO gap below 0.05 Eh or 15 cycles without
  getting close starts the SCF again from the beginning on the full grid
  (`ECCE_QM_FULL_GRID` switches the small grid off). Compare states over many
  molecules when touching this, not one.
* **No run with the small grid ends unconverged where the full grid would
  converge**: when the gap closes, progress stops for 15 cycles or the cycles
  run out, `restart_full` begins again from the starting orbitals with all the
  cycles asked for. Before that rule, B2 and singlet O2 started from their own
  converged orbitals never ended: the way back was only open until the grid
  difference had been taken, and a good start takes it in the first cycle.
  `state_sweep.py` covers starts from atoms, from stored orbitals and moved ones.
* **Some Lebedev rules have negative weights** (74, 230, 266 points): a cut on
  small weights must look at the absolute value.
* **CPHF** solves all perturbations in one common subspace: 308 response
  densities for the 48 perturbations of a 16-atom molecule instead of about
  700. `XcIntegrator::kernel` takes first-order densities as `W C^T + C W^T` and
  returns the response times `C`, all the equations use.
  The projected matrix is solved as it comes out, by LU: symmetrising it left a
  residual inside the subspace that never went away, and far from a minimum it
  is indefinite. The result was a silent fall-back to finite differences.
* The last Hessian of a transition-state search is the one for the final
  frequencies (`derivatives` in main.cpp keeps it).
* Small Eigen products inside a loop over perturbations go in an `omp parallel
  for`: Eigen otherwise shares out each of them, which on a busy machine cost
  more than the work.
* An open d shell may point anywhere on an anisotropic grid, so the same
  converged state differs by 1e-7 (TiO) to 1e-4 Eh (Ti) between thread counts,
  before this change as well. Do not hold such a case to 1e-8.
* CPHF divides by orbital energy differences. A gap that is not above 1e-5 Eh
  and a residual that is not finite are errors (`rhf_hessian` throws, main.cpp
  takes finite differences and writes `hessian_note`): `NaN >= 1e-10` is false,
  so without the check the solver would count as converged at once and give a
  Hessian without the response.

What each change did to the numbers, for tracing a wrong one later (B3LYP/6-31G*,
4 threads; benzene | 16-atom Diels-Alder transition state):

| change | where | effect on results | effect on time |
|---|---|---|---|
| points with \|w\| < 1e-15 left out | `make_grid` | energy 6e-12 \| 6e-12 Eh; 8 % fewer points | about 4 % of the SCF's grid time |
| small first grid | `run_scf` | energy 1e-12, gradient 1.2e-8 \| 9e-8 Eh/bohr (the SCF ends at another point inside its threshold), frequencies 1e-4 cm-1 | grid time of the SCF 0.87 to 0.38 s (benzene) |
| CPHF in one subspace | `rhf_hessian` | below the printed digits (1e-4 cm-1) | kernel 18.4 to 10.7 s \| 43.9 to 20.8 s |
| kernel on occupied orbitals, AVX2 loops | `XcIntegrator`, `kernels*` | energy below 1e-12 Eh | kernel 60 to 18.4 s \| 152 to 43.9 s |
