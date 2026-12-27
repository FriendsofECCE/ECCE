---
type: pitfall
title: "ECCE-QM exchange and correlation apart (#1570): parts from the parent functional, exact exchange at weight 1"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/xc.cpp", "src/qm/xc.hpp", "src/qm/scf.cpp", "src/qm/main.cpp", "src/qm/output.cpp", "scripts/parsers/ecceqm.desc", "scripts/parsers/ecceqm.parse", "data/client/config/properties", "tests/qm/xc_parts/xc_parts_test.py"]
issues: [1570]
---
* **`XcIntegrator::energy_parts()`** evaluates each libxc part through the
  *initialised parent* (`func_aux[i]`, `mix_coef[i]`), never by initialising the
  part's id on its own: the attenuated parts of CAM-B3LYP (ITYH) and LC-wPBE (HJS)
  get the parent's omega only that way; alone they have libxc's default omega and
  the split is wrong without an error. A functional with no parts (wB97X) has
  kind exchange-correlation: `split` is false and no x/c lines are printed.
* **`energy_components()`** runs once, from main.cpp, before each final
  `write_text_output`, on `D_a`/`D_b` of the final orbitals (not the SCF's last
  input density), so x + c matches `energy_xc` to about 1e-9, not exactly.
  Exact exchange is `e_exchange_hf / exx` for HF and global hybrids (no extra
  work) and one K build otherwise: for a pure functional without density fitting
  that rebuilds the in-core `EriStore` (the SCF's is gone by then). Range-separated:
  K over the full 1/r, not the attenuated store.
* Properties `EXDFT`, `ECDFT`, `EXEXACT` (group Components in
  `data/client/config/properties`).
* References: Psi4 1.11 on nerdegg, parts by a `VBase` built from an x-only or
  c-only superfunctional on the converged density, exact exchange from a `JK`
  object; `tests/qm/xc_parts/README.md`.
