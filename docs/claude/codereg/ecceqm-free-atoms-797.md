---
type: pitfall
title: "ECCE-QM free atoms (#797): the turning of an open shell is a zero mode; fixed parity removes it, 4s-3d mixtures need a downhill search"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/atom.cpp", "src/qm/atom.hpp", "src/qm/scf.cpp", "tests/qm/free_atoms_test.py", "tests/qm/roks_atoms_test.py"]
issues: [797, 790]
---
* **What it does**: docs/qm/README.md, "Free atoms".
* **The cause was not noise in the sums.** The sums differ in the last digits between thread
  counts; the ordinary SCF amplifies that, because turning the open shell costs
  no energy and the spherical start leaves the choice of the filled orbitals to
  the eigenvector routine. With the parity fixed the same threaded sums give
  energies equal to 1e-11 Eh in 2 to 50 cycles.
  Neither fixed-order sums nor a looser criterion is needed.
* **Many old "converged" energies were excited states**: ROHF and ROKS of Sc,
  Ti, V, Fe, Co and Ni up to 145 mEh too high (def2-SVP).
* **DIIS cannot sort out 4s-3d mixtures.** With aufbau inside one parity it jumped
  between 4s and 3d for 40 cycles, and ROPBE Ni ended in one of three states up to
  10 mEh apart, by rounding. `descend` only goes down, so a start leads to one
  minimum whatever the last digits are.
* **Fixed parity is not enough for PBE**: solutions with a threefold axis (4s mixed
  with the 3d a1 orbital along [111], e pairs whole) lie lower: UPBE Co 4.2 mEh,
  ROPBE Co 4.3 and Fe 3.3, UPBE Ti 0.26 (def2-SVP). `trigonal_frame` gives each of
  their orbitals a label as parity does, so rounding has no zero mode there either.
* **The ordinary SCF as one more candidate does not work**: on the unpruned grid
  it gave Co 0.03 mEh and ROPBE Fe 42 mEh apart with 1 and 2 threads, and needs
  up to 600 cycles. Its Fe and Ni energies that looked 0.05-0.1 mEh lower (def2-SVP) came from the pruned grid.
* **How to check for a lower state**: random determinants in the 4s-3d space through
  `descend` with one label for all functions. No symmetry, no DIIS: independent of
  the starts, though not of the Fock matrices.
* An atom with ghost centres (counterpoise) still takes the ordinary SCF.
