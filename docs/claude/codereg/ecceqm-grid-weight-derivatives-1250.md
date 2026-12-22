---
type: pitfall
title: "ECCE-QM: the DFT gradient includes the grid's motion; the torque and the analytic Hessian do not follow from it (#1250)"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/grid.cpp", "src/qm/xc.cpp", "src/qm/optimizer.cpp", "src/qm/hessian.cpp", "tests/qm/gradient_test.py"]
issues: [1250, 1124, 568]
---
The gradient of E_xc on the grid has three parts, and two alone are worse than
one: the basis functions move, the points of an atom move with it
(`Grid::atom`; minus the sum of the basis-function terms at that point), and
the Becke weights change (`BeckePartition::add_log_gradient`). `make_grid` and
the gradient share `BeckePartition`, so a change of the partition cannot reach
only one of them.

* **Judge the gradient on 50/194**, not on the default grid: an error in the
  grid terms is about 100 times larger there, while the right gradient agrees
  with central differences to 1e-8 on either.
* **The net torque is not zero** and must not be made a test: the Lebedev grids
  do not turn with the molecule, so the energy depends on its orientation. The
  gradient reports that torque correctly (LiF, default grid: 3e-5 to 7e-5
  Eh/bohr x bohr, up to 7e-4 on 50/194). The optimiser therefore still has to
  project rotation out (#1124); the projection of the net force does nothing
  for DFT any more.
* **Cell functions reach 1e-30 and s = 0.** The derivative is taken as
  P d(ln P), and a factor that is exactly 0 has a derivative that is 0 to
  rounding, so it is skipped, never divided by.
* The analytic Hessian holds points and weights fixed, so it is not the exact
  derivative of this gradient; the difference shrinks with the grid (numbers in
  `ecceqm-analytic-rks-hessian.md`).
* Cost: the grid part of the gradient takes about 1.5 times as long for benzene
  and twice for 16 atoms (3.9 to 7.8 s on one thread of an i7-4930K).
