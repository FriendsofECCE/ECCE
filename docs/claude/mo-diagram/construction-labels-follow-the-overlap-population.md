---
type: pitfall
title: "Construction labels: * is the sign of the overlap population, not the order of the levels"
area: mo-diagram
paths: ["src/tdat/chemistry/ModelLabels.C", "tests/modellabels/modellabels_test.C"]
issues: [828, 458]
---
A heteronuclear diatomic must not be named by correlation with a model that has
no s-p overlap: H 1s / F 2p *is* an s-p overlap, so HF's levels were handed the
pairs left over (3sigma got sigma*(H 1s/F 2s)). Each level is named from its own
overlap population between the two sides, shell pair by shell pair:

- `*` only if the sum is negative;
- the parents are the largest pair of that sign, and a second shell with at
  least 0.6 of it is named too: HF 4sigma is sigma*(H 1s/F 2s+2p);
- under 5 % on one side: nb.

CO's 4sigma is therefore sigma(C 2s/O 2p): +0.23 against -0.17 for C 2s/O 2s.
Around a central atom the parent is the centre's leading shell and the sign is
the sum over all ligands, not the phase against the leading one.
Homonuclear diatomics keep the names from inversion symmetry and the unmixed
model; there s-p mixing hides the textbook parentage, not the sign.
