---
type: map
title: "ECCE-QM range-separated hybrids (#563): two sets of integrals, libxc's sign convention, which LC-wPBE"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/xc.cpp", "src/qm/xc.hpp", "src/qm/integrals.cpp", "src/qm/scf.cpp", "src/qm/gradient.cpp", "tests/qm/range_separated/range_separated_test.py"]
issues: [563]
---
* **`FunctionalSpec::exx` is not all of the exchange**: the exchange operator is
  `exx/r + lr erf(omega r)/r`. New code that uses `fs.exx` alone gives a wrong
  number without a message for these functionals; test `range_separated()` and add the
  long-range part or refuse. For LC-wPBE `exx` is 0.
* **libxc's convention** is alpha for the full operator and beta for the
  *short-range* (erfc) part, so `exx = alpha + beta`, `lr = -beta`.
* `AttenuatedCoulomb` sets libcint's `PTR_RANGE_OMEGA` for as long as it lives; all
  integrals and derivative integrals then change, the Schwarz bounds too. CMake's
  `WITH_RANGE_COULOMB OFF` has no effect in libcint 6.1.3.
* **LC-wPBE is `HYB_GGA_XC_LC_WPBE_WHS`**: `HYB_GGA_XC_LC_WPBE` has steps in its
  energy (gradient off by up to 3e-5 hartree/bohr), the same in libxc 5.2.3 and 7.0.0.
* Second derivatives: `xc_analytic_hessian_supported()` says no, so frequencies
  use finite differences; excited states and density fitting are refused.
