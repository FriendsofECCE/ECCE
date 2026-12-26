---
type: pitfall
title: "ECCE-QM analytic RKS Hessian: moving grid, what it agrees with, which functionals"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/hessian.cpp", "src/qm/xc.cpp", "src/qm/ao.cpp", "tests/qm/unit_test.cpp", "tests/qm/dft_hessian_check.cpp"]
issues: [394]
---
`rhf_hessian` also does closed-shell Kohn-Sham (LDA, GGA, global hybrids:
svwn, pbe, b3lyp, pbe0). `xc_analytic_hessian_supported` decides from libxc
(family LDA/GGA/HYB_GGA, fxc present, `cam_omega == 0`), so a meta-GGA or a
range-separated hybrid added to `functional_by_name` later stays on finite
differences without further code. UKS takes the same code over two spin
channels (ecceqm-analytic-uhf-uks-hessian.md), CPCM and D3 are in
ecceqm-analytic-cpcm-hessian.md. A field and IVO virtuals (non-canonical,
the CPKS denominators assume canonical) stay on finite differences.
* The exact-exchange part is the RHF code with every exchange term scaled by
  `exx`; the XC part is `XcIntegrator::hessian_terms` (skeleton second
  derivatives and dVxc/dx at fixed density) and `XcIntegrator::kernel`
  (fxc response, called inside every CPKS iteration). GGAs need third AO
  derivatives (`AoValues::d3`, `ao_d3_index`).
* libxc must be built with fxc: the vendored build sets `DISABLE_FXC OFF`;
  Debian's libxc-dev has it.
* Points and weights move with the atoms, as in the gradient (since #1539; see
  ecceqm-fock-derivative-screening.md), so analytic and finite differences
  agree on any grid; only the smaller response grid is left (below 0.1 cm-1).
* **Don't split the grid batches by atom to move the points**: the potentials
  of the first-order densities (one matrix product per coordinate and batch)
  then run on a third of the points each and scatter as often, which made
  `hessian_terms` 3 to 4 times slower. `hessian_terms` sorts the points of a
  batch by atom and separates only the cheap steps. `qm_unit` compares it with
  a sum over one-atom grids, and `BeckePartition::add_hessian` with a plain sum.
* Benchmark program: `qm_dft_hessian_check` (EXCLUDE_FROM_ALL; `ninja
  qm_dft_hessian_check`), arguments in its header.
* Reference numbers with the grid still held fixed (99/590 pruned, step 0.002 bohr, H2O/NH3/C2H4/CH2O x
  SVWN/PBE/B3LYP x 6-31G*/def2-SVP): max |dH| 1.7e-6 to 7.2e-5 (largest for
  CH2O), frequencies within 0.06 cm-1, dipole derivatives within 1.7e-5 au.
  Benzene B3LYP/6-31G* frequency run on 4 threads: 191 s analytic, 594 s
  finite differences.
