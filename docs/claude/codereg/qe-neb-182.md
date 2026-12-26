---
type: map
title: "Quantum ESPRESSO NEB: neb.x beside pw.x, energies and positions from <prefix>.path"
area: codereg
paths: ["scripts/parsers/ai.qe", "scripts/parsers/qe_path.py", "scripts/parsers/qe.nebpath", "scripts/gensub", "src/dsm/edsiimpl/QstStructures.C", "src/tdat/chemistry/AtomMap.C", "scripts/parsers/ai.cp2k"]
issues: [182]
---
- One input file: `&PATH`, then a pw.x input with `BEGIN_POSITIONS`. neb.x 6.7 accepts `-in`, so the machine's
  command is kept; `gensub` (`QE_NEB`) replaces `pw` by `neb` in the last part of the program's path.
- neb.x writes no pw.x output to stdout (that is in `<outdir>/<prefix>_N/PW.out`). `<prefix>.path` in the run folder
  has energies (Hartree) and positions (bohr) of the same step; `qe.nebpath` compares them with the last table.
- `CI_scheme = 'auto'` chooses the image of highest energy. The spring constants are in Hartree atomic units.
- **Never fit the ends of a path in a crystal with a rotation.** `nebMatch` uses `AtomMap::mapPeriodic` when the
  code's edml says `Periodic` and the structure has a cell: atoms only move by whole lattice vectors. A common shift
  is reported, not removed: positions relative to the k-point grid's symmetry or to fixed atoms may be intended.
  `neb_product.xyz` carries `Lattice="..."` of the product's own cell; ai.qe and ai.cp2k refuse one that differs.
- CP2K's `ROTATE_FRAMES` and `ALIGN_FRAMES` default to T and turn the replicas inside the fixed cell: ai.cp2k writes F.
- Test: `tests/parsers/qe_neb_test.py`, with an H + H2 run of neb.x 6.7.
