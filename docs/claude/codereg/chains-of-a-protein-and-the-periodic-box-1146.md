---
type: pitfall
title: "Rg and RMSD of several chains: gmx gyrate leaves each chain in the image it was written in, and a pulled chain near half the box links to the wrong end of a stack"
area: codereg
paths: [src/util/mdanalysis/MdWhole.C, include/util/MdWhole.H, src/apps/mdanalysis/mdanalysis.C, scripts/ecce_gmxanalysis.py, scripts/ecce_umbrella.py, src/apps/builder/GmxAnalysisPanel.C, tests/mdanalysis/whole_oracle.py, tests/gromacs_md/no_gmx_chain_test.py]
issues: [1146]
---
- `Whole` (MdWhole.C) makes molecules whole along their bonds, gathers up to 64
  in the first frame and follows each centre from there. `gmx gyrate` and
  `gmx rms` only make molecules whole, so their Rg of a five-chain protein was
  up to 1.2 nm off; compare after `gmx trjconv -pbc cluster`, or `-pbc nojump`
  for a chain that leaves. `gmx gyrate` also folds distances beyond half the
  box: give the frames a wide box first (`trjconv -box`).
- Gathering by nearest neighbour is wrong for a window that starts with a chain
  0.49 of the box away: its image is nearer to the far end of the stack. The
  `pull` lines of whole.txt (from the .mdp's pull groups and `; ecce-group`
  lines) decide it: GROMACS keeps the two groups' distance below half the box.
- Start structures of windows stay as the trajectory has them, molecules cut by
  the box, as `gmx trjconv -dump` gives them; grompp takes them.
- What needs gmx is one list, `needs_gmx()` in `ecce_gmxanalysis.py`; the panel
  only shows its reasons.
