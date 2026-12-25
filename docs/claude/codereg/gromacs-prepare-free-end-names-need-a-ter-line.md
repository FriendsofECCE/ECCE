---
type: pitfall
title: "GROMACS Prepare, free ends: pdb2gmx knows O1/O2 and HT1 only at an end that a TER line follows"
area: codereg
paths: [scripts/parsers/gmx_ends.py, scripts/gensub, scripts/parsers/gromacs.launchpp, tests/gromacs_md/gmx_ends_test.py]
issues: [1509]
---
- `xlateat.dat` (protein-cterm, protein-nterm) turns O1/O2, OT1/OT2, OC1/OC2, OT
  and HT1-3 into O/OXT and H1-3 for every force field, but pdb2gmx counts the
  ends for it by TER lines. It splits chains by chain id too, so a chain
  followed by water or by the next chain without TER is a chain whose end is
  not translated: "Atom O1 in residue LYS 8 was not found in rtp entry".
  With TER the same file works; test without TER.
- Which names then fail depends on the force field (its own names pass: O1/O2
  in GROMOS and OPLS-AA, OT1/OT2 in CHARMM27, OC1/OC2 in AMBER). O/OXT passes
  in all of them with and without TER, so nothing is looked up per force field.
- HN1-3 at the start is in no table and stops even with TER; hydrogens matter
  only with `IGNH=0`.
- HXT or HO at the end with `IGNH=0` stops every force field, whatever the
  oxygens are called. Not handled: dropping it would change what the user asked
  for, and AMBER has no protonated end.
- A residue is an end when the next one has no N, CA and C and is not a cap. A
  ligand with those three names right behind the chain hides the end.
- `gmx_ends.py` holds the Python and the awk of it: change both. The test
  compares them. gensub's parity test carries the shell part as a divergence.
