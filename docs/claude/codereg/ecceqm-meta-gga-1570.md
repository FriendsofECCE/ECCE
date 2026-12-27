---
type: pitfall
title: "ECCE-QM meta-GGAs (#1570): tau terms only in energy and gradient, the r2scan prefix, the radial grid"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/xc.cpp", "src/qm/xc.hpp", "src/qm/input.cpp", "scripts/parsers/verifyinput", "scripts/parsers/ECCE-QM.expt", "tests/qm/meta_gga/meta_gga_test.py"]
issues: [1570]
---
* **`FunctionalSpec::mgga`** (r2scan, tpss, tpssh) adds tau = 1/2 sum D grad(phi).grad(phi)
  to `XcIntegrator::compute()` and `gradient()` only. `kernel()` and `hessian_terms()`
  throw for it and `xc_kernel_supported()` says no, so excited states are refused and
  frequencies take the finite-difference path in main.cpp. Adding tau to the kernel is
  the work for an analytic meta-GGA Hessian or TDDFT; until then do not let a meta-GGA
  reach those functions, they would silently drop the tau response.
* **libxc family**: libxc 5.x calls TPSSh `XC_FAMILY_HYB_MGGA`, libxc 6+ has no hybrid
  families (`XC_FAMILY_MGGA`). `is_mgga()` in xc.cpp takes both; a plain
  `family == XC_FAMILY_LDA ? lda : gga` dispatch would hand a meta-GGA to
  `xc_gga_exc_vxc` and give garbage without an error.
* **`r2scan` starts with the restricted prefix `r`**: input.cpp, verifyinput and
  ECCE-QM.expt strip r/u/ro only when the whole word is not already a method;
  `r2scan` -> 2scan was the first bug.
* **Grid**: r2SCAN on 99 radial points is 1-3e-6 Eh from the converged grid (Psi4's
  unpruned 99/590 too); 150 radial points bring it within 1e-7. Without a `grid` line
  a meta-GGA gets 150 radial points (input.cpp).
* Reference numbers: Psi4 1.11 (libxc 7.2.2) on nerdegg (`~/psi4/env/bin/psi4`),
  tests/qm/meta_gga/README.md; ECCE-QM on libxc 5.2.3 agrees to 4e-9 Eh closed shell,
  6e-8 open shell on the same 250/974 grid.
