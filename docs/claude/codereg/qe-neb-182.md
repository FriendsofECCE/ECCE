---
type: map
title: "Quantum ESPRESSO NEB: neb.x beside pw.x, energies and positions from <prefix>.path"
area: codereg
paths: ["scripts/parsers/ai.qe", "scripts/parsers/qe_path.py", "scripts/parsers/qe.nebpath", "scripts/gensub", "src/dsm/edsiimpl/QstStructures.C"]
issues: [182]
---
- One input file: `&PATH`, then a pw.x input with `BEGIN_POSITIONS`. neb.x 6.7 accepts `-in`, so the machine's
  command is kept; `gensub` (`QE_NEB`) replaces `pw` by `neb` in the last part of the program's path.
- neb.x writes no pw.x output to stdout (that is in `<outdir>/<prefix>_N/PW.out`). `<prefix>.path` in the run folder
  has energies (Hartree) and positions (bohr) of the same step; `qe.nebpath` compares them with the last table.
- `CI_scheme = 'auto'` chooses the image of highest energy. The spring constants are in Hartree atomic units.
- **Open:** `nebMatch` (`QstStructures.C`) fits the product onto the reactant with a rotation. In a crystal the
  rotated positions no longer match the cell. This concerns CP2K as well.
- Test: `tests/parsers/qe_neb_test.py`, with an H + H2 run of neb.x 6.7.
