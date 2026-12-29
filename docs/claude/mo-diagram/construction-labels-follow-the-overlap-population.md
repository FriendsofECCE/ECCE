---
type: pitfall
title: "Construction labels: * is the sign of the overlap population, not the order of the levels"
area: mo-diagram
paths: ["src/tdat/chemistry/ModelLabels.C", "tests/modellabels/modellabels_test.C"]
issues: [828, 458, 1593]
---
A heteronuclear diatomic must not be named by correlation with a model that has
no s-p overlap: H 1s / F 2p *is* an s-p overlap, so HF's levels were handed the
pairs left over (3sigma got sigma*(H 1s/F 2s)). Each level is named from its own
overlap population between the two sides, shell pair by shell pair:

- `*` only if the sum is negative;
- the parents are the largest pair of that sign, and a second shell with at
  least 0.6 of it is named too: HF 4sigma is sigma*(H 1s/F 2s+2p);
- under 5 % on one side: nb.

The largest pair alone must not decide: in CO 4sigma C 2s/O 2s antibonding and
C 2s/O 2p bonding cancel, and which is larger depends on the method. A level is
nb when |total| is under 0.30 of the sum of the |shell-pair parts| (the gap in 35
small molecules is 0.25, CO2, to 0.34, CH) or under 0.035 (`overlapSign`).
CO 4 and 5sigma are nb in the model (0.10, 0.02) and in B3LYP/6-31G* (0.03, 0.27).

The label names the side with at least 70 % of the level, otherwise both. The model
puts 59 % of CO 4sigma on C, B3LYP 79 % on O: do not turn the model's larger side
into a lone pair.
Around a central atom the parent is the centre's leading shell and the sign is
the sum over all ligands, not the phase against the leading one. sigma/pi/delta
is the part of that overlap population, of the level's sign, from the ligand
part split by nodal planes about each bond, not the ligand fragment orbitals the
level is made of: the bare F6 cluster mixes its sigma and pi t1u sets about
50/50, so SF6 4t1u is half sigma by composition but its S-F overlap population
is 0.067 sigma against 0.030 pi (#1593). `sigmaShare` is still the composition.
Homonuclear diatomics keep the names from inversion symmetry and the unmixed
model; there s-p mixing hides the textbook parentage, not the sign.
