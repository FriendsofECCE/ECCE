---
type: pitfall
title: "ECCE-SE TS from two ends: the path holds the reacting bonds, it does not interpolate conformations"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/xtb/run.cpp", "src/qm/tspath.cpp", "src/qm/tscheck.cpp", "tests/xtb/ts_test.py", "tests/xtb/ts_ends"]
issues: [1547, 1480]
---
Reactant and product optimised separately almost never share their
torsions. The interpolated path of `qm::interpolate_path` (pair distances,
unrelaxed images) then has to turn every torsion as well as make the bonds:
for the Claisen rearrangement of allyl vinyl ether from the chair-nearest
conformers it was 28 bohr long with 130 kcal/mol bumps, and the saddle
found was a torsion (C1-C6 3.65 A, O3-C4 1.43 A). Kabsch and H numbering
did not decide it (no numbering warning; mirror images have the same pair
distances, so IDPP cannot tell them apart anyway).

`ecce-se` therefore holds the bonds made or broken (`qm::reaction_bonds`:
under 1.3x the covalent sum at one end, over 1.6x at the other) at values
stepped from each end, relaxes everything else, frees the last image, and
starts the search from the top of the lower path. Lengths beyond 2x the
covalent sum count from 2x. From the reactant side this gave the chair
(C1-C6 1.94, O3-C4 1.59 A, -494 cm-1, 21 kcal/mol); from the product side
the boat (6 kcal/mol higher) - so both sides are needed.

Ends with a reacting pair more than 3.5x its covalent sum apart (extended
conformers, 5-6 A) give a junk held path (the chain folds through strained
structures): they get `ts_warning the ends are too far apart` and the old
interpolated path. Without any bond made or broken (a rotation, an
inversion) the interpolated path is used as before. ECCE-QM
(`src/qm/main.cpp`) still uses only the interpolated path.
