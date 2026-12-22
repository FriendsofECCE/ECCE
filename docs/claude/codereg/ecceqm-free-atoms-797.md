---
type: pitfall
title: "ECCE-QM free atoms (#797): the turning of an open shell is a zero mode; fixed parity removes it"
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
* **The same state along other axes is not the same start.** Ni 3d8 with holes
  z2 and xy has the energy of z2 and x2-y2, but only the second can reach the
  4s-3d mixed PBE solution, 10 mEh lower. Compare energy and the number of
  electrons per parity before dropping a start as known.
* **A mixed solution needs aufbau inside the parity** and about 20 cycles; overlap
  occupation goes back to the pure state.
* **Still above the lowest state, on purpose not hidden**: solutions with a
  threefold axis (D3d: 4s mixed with z2 along [111], the e pairs whole). UPBE Co
  by 4.2 mEh, ROPBE Fe by 1.3, UPBE Ti by 0.3 (def2-SVP, against unconverged or
  slow runs of the ordinary SCF). The way to them would be Fock matrices averaged
  over the permutations of x, y and z, with whole e pairs filled.
* An atom with ghost centres (counterpoise) still takes the ordinary SCF.
