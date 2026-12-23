---
type: pitfall
title: "xtb and a lone ion beside a rigid cluster (#643): $fix never moves it, --chrg gives it charge 0"
area: codereg
section: "Getting a calculation set up (the \"code registration\" system)"
paths: ["src/tdat/chemistry/IonStarts.C", "src/apps/builder/StartsRun.C"]
issues: [643]
---
- With the cluster in `$fix` and one free atom, xtb 6.7.1's optimiser reports
  "converged" without moving the atom. `scanSites` therefore settles the ion
  itself from `--grad` (files `energy`, `gradient`).
- GFN-FF with `--chrg Q` alone puts the whole charge on the first fragment; a
  free ion gets 0. `.CHRG` needs two lines, the total and one value per fragment
  in the order of their first atoms, and `--chrg` must be left out. The output
  line `#fragments for EEQ constrain: N` tells how many fragments xtb sees.
- Energies of different places compare only with one shared `gfnff_topo`, made
  with the ion too far away for a bond. Otherwise they differ by 0.02 Hartree.
- The ion then has no bond, so it stays further out than in reality (Na-O 3.1 A),
  and a small or highly charged one can collapse onto an atom (`fused`).
