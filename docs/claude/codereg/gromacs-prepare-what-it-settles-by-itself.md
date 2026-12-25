---
type: map
title: "GROMACS Prepare: what gmx_protein.py settles in the PDB file before pdb2gmx, and what it only warns of"
area: codereg
paths: ["scripts/parsers/gmx_protein.py", "scripts/parsers/gromacs.launchpp", "scripts/gensub", "tests/gromacs_md/gmx_protein_test.py"]
issues: []
---
The rule: warn, never block; the user's file is never changed, only the copy for pdb2gmx. A note is
`ECCE-PREPARE ...` in the output, a warning `ECCE-PREPARE WARNING: ...`; the launch check lists both and says
"accepted" only without warnings.

- **Gap.** pdb2gmx bonds each residue to the next of its chain at any distance and exits 0 (its "Long
  Bond" is only in the output). C-N over 0.25 nm gets a TER line, so both sides are free, charged ends;
  `-merge all` keeps them apart too. A cap would need atoms the file does not have.
- One residue alone between two gaps stops the AMBER force fields ("standalone residue"); others take it.
- **Cut by the cell.** If a whole cell brings N within 0.25 nm of C it is no gap: the chain is walked and
  put together. Side chains count too (over 1 nm from their CA). The 1 x 1 x 1 CRYST1 of NMR files is no cell.
- **States.** `-ignh` drops the hydrogens, so the residue is renamed first. HISH, HISD, HISE and LYSN work in every
  force field through its `.r2b`. ASPH and GLUH do not: pdb2gmx turns them back into ASP and GLU without stopping.
  AMBER takes ASH/GLH, CHARMM27 ASPP/GLUP, OPLS-AA and GROMOS only the `-asp`/`-glu` menus, which 9.7 does not
  answer: a warning instead (`MENU`; 9.8 answers them).
- A Cys without HG counts as a thiolate only if the file has other hydrogens that can turn, and no S is near.
- What is still too long after that is counted from pdb2gmx's own output (`part=long`).
- `gmx_protein.py` holds the Python and the awk of it: change both. The test compares them. The pipe is
  ions, protein, pdb2gmx (9.8 has ends and caps after protein; 9.7 treats no caps).
- **Alternate locations.** The first place with every heavy atom of the others is used; if none is complete, the first
  plus the atoms it lacks, with a warning. Two kinds of residue under one number count as places of one residue.
- pdb2gmx reads only the first MODEL, and bonds no disulfide between chains that `-merge` keeps apart; both without a word.
- pdb2gmx calls waters with four or five sites HO4 and HO5 in the .gro, but SOL in the topology.
- Not solved: with `-merge all`, ions listed after the waters are counted as SOL in the topology, for every water model,
  and grompp stops ("number of coordinates ... does not match").
