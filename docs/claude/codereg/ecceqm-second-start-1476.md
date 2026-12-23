---
type: map
title: "ECCE-QM second SCF start (#1476): when it runs, how its limits were chosen, why paths do not jump"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/scf.cpp", "src/qm/scf.hpp", "src/qm/main.cpp", "src/qm/output.cpp", "tests/qm/second_start_test.py", "tests/qm/state_sweep.py"]
issues: [1476, 1472]
---
* **What it does**: docs/qm/README.md, "Second start at a small gap". `run_scf`
  is the loop over starts, `solve_scf` one SCF; `Shared` holds integrals and grid.
* **The limits** (`small_gap_limit`) come from forcing the second start on 562
  closed-shell and 315 open-shell cases (molecule, method, basis;
  `ECCE_QM_SECOND_START=all`, `-v` prints gap and energy of every start). Lower
  solutions of closed shells were at gaps of 0.20 to 0.52 Eh with Hartree-Fock
  and 0.05 to 0.08 with DFT. Not caught, on purpose: C2/STO-3G (0.402, 0.3 mEh)
  and N2 at 1.5 A (0.50 to 0.52, 1 to 10 mEh) with Hartree-Fock, triplet B2 with
  UB3LYP (0.12 to 0.13, 7 to 12 mEh); a wider limit would take in LiF and the
  acenes. Of ordinary closed shells only anthracene with Hartree-Fock triggers.
* **Only without a usable guess.** Everything after the first geometry passes the
  last result to `run_scf`, so it cannot change state there. New code that
  calls `run_scf` for a point of a path must pass a guess, or it may jump.
* **A result carries the first geometry's note** (`second_start`, `first_gap`,
  `lower_by`, copied on in `main.cpp`'s `evaluate`).
* **Turning alpha and beta of an unpolarised UHF singlet separately polarises
  it**, also by accident: the two orbital sets may differ in sign. `turned`
  copies alpha to beta.
* **5e-5 Eh is the margin** because a p or d shell turned against the grid changes
  the energy a little, and Fe and TiO with PBE gave differences up to 2e-5 that
  mean nothing; the smallest real one was 1.4e-4 (benzene radical ions).
* ROHF gaps are taken from the alpha and beta Fock matrices, not from the
  eigenvalues of the effective one, whose blocks are a convention.
* **It is not a stability analysis**: closed-shell Hartree-Fock with every bond at
  2.2 A has several low solutions that hold when HOMO and LUMO are turned.
  Which one is found depends on the orientation: N2/STO-3G 7.4 mEh apart
  (8 of 24 orientations end in the upper one; without the second start all end
  250 mEh higher), H2O/6-31G* 0.13. Turning by -45 degrees as well settles only
  H2O/6-31G* and doubles the cost. These cases, and H2O/STO-3G (0.9 mEh, exact
  against fitted), are the `TWO_STATES` of `state_sweep.py`.
* N2+ at ROB3LYP/6-31G* (1.12 A) is found only sometimes: -108.893092 or, 36 mEh
  higher, -108.856835, by the number of threads and the machine. With every pair
  tried (`ECCE_QM_SECOND_START=all`) it is always found, so the pair that leads
  there lies near the gap limit or in a degenerate pi pair.
* The second start of a DFT run uses the full grid from its first cycle: the small
  grid must not decide the state (`qm_grid_speed` caught it).
* An SCF that does not converge gets no second start.

* **guess_mix is the other start** (#1198): `broken_symmetry_scf` runs the closed-shell search first, then the polarised one; `look` in `main.cpp` decides at the start of a run, of each scan point and of a path's other side, so an optimisation or a path never jumps between them. The second-start check is not made for it.
