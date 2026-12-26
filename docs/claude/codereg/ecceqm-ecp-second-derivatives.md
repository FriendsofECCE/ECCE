---
type: map
title: "ECCE-QM core potentials in the analytic Hessian: which charge, which derivatives, what each check sees"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/ecp.cpp", "src/qm/hessian.cpp", "src/qm/vibration.cpp", "tests/qm/ecp/ecp_freq_test.py"]
issues: [1197]
---
`ecp_derivatives` gives, per potential, `(grad i|V|j)`, `(grad grad i|V|j)` and
`(grad i|V|grad j)`; `add_first`/`add_second` in `hessian.cpp` place them, with the
potential's own atom from translation invariance.
* The nuclear terms and the dipole derivatives must use `Atom::nuclear_charge()`
  (Z minus the core), never `Atom::Z`. With `Z` the Hessian is wrong by the core
  charge, and the translation check does not see it: the sums over atoms still vanish.
* The translation check is blind to the potential's terms too, because they are
  completed by translation. The rotation check sees them; so does the comparison
  with finite differences in `ecp_freq_test.py`.
* libcint has no `int3c1e_ipip1`/`ipvip1`: the local part differentiates the shells
  itself (l-1, l+1 per derivative) with the Cartesian integral and libcint's own
  s and p factors, then `cart_to_spherical`.
