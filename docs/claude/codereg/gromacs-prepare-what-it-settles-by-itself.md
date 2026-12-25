---
type: map
title: "GROMACS Prepare: what gmx_protein.py settles in the PDB file before pdb2gmx, and what it only warns of"
area: codereg
paths: ["scripts/parsers/gmx_protein.py", "scripts/parsers/gromacs.launchpp", "scripts/gensub", "tests/gromacs_md/gmx_protein_test.py"]
issues: []
---
The rule: warn, never block; the user's file is never changed, only the copy for pdb2gmx. A note is
`ECCE-PREPARE ...` in the output, a warning `ECCE-PREPARE WARNING: ...`; Verify lists both and says
"accepted" only without warnings.

- **Gap.** pdb2gmx bonds each residue to the next of its chain at any distance and exits 0 (its "Long
  Bond" is only in the output). C-N over 0.25 nm gets a TER line, so both sides are free, charged ends;
  `-merge all` keeps them apart too. A cap would need atoms the file does not have.
- One residue alone between two gaps stops the AMBER force fields ("standalone residue"); others take it.
- **Cut by the cell.** If a whole cell brings N within 0.25 nm of C it is no gap: the chain is walked and
  put together. Side chains count too (over 1 nm from their CA). The 1 x 1 x 1 CRYST1 of NMR files is no cell.
- **States.** `-ignh` drops the hydrogens, so the residue is renamed first. HISH, HISD, HISE and LYSN work in every
  force field through its `.r2b`. ASPH and GLUH do not: pdb2gmx turns them back into ASP and GLU without stopping.
  AMBER takes ASH/GLH, CHARMM27 ASPP/GLUP, OPLS-AA and GROMOS only the `-asp`/`-glu` menus (`gmx_caps.py`, `acids`).
- A Cys without HG counts as a thiolate only if the file has other hydrogens that can turn, and no S is near.
- What is still too long after that is counted from pdb2gmx's own output (`part=long`).
- `gmx_protein.py` holds the Python and the awk of it: change both. The test compares them. The pipe is
  ions, protein, ends, caps: a new TER must come before the ends are looked for.
- **Alternate locations.** The first place with every heavy atom of the others is used; if none is complete, the first
  plus the atoms it lacks, with a warning. Two kinds of residue under one number count as places of one residue.
- pdb2gmx reads only the first MODEL, and bonds no disulfide between chains that `-merge` keeps apart; both without a word.
- pdb2gmx calls waters with four or five sites HO4 and HO5 in the .gro, but SOL in the topology.
- With `-merge all` pdb2gmx counts ions listed after the waters as SOL, for every water model, and grompp stops; the job
  puts their names back into `[ molecules ]`.
- **Solvated already?** pdb2gmx writes the extent of the atoms as the box when the file has no CRYST1, and 0.1 nm for
  1 1 1. The rule in gensub counts waters per heavy atom of the chains (a crystal has 0.1 to 0.3) and looks whether the
  chains touch their image; without a usable cell it draws the box round the atoms.
- A jump in the residue numbers is never closed over the wall. A Cys or Lys with a covalent partner keeps its usual
  state, and a ligand moves with its chain.
- **Nucleic acids:** gaps are looked for from O3' to P; the phosphate after a gap goes, because AMBER has none at a 5' end.
  With charmm27 even a whole strand fails without `-ter`: pdb2gmx takes the first end of its list, NH3+ and COO-. So
  `-ter` is given for nucleotides with `charmm*`, and `gmx_caps.answers` picks 5' and 3' (5TER, 3TER in newer sets).
