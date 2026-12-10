---
type: pitfall
title: "ChemDisplay's culling octree must be sized from residues too: Cartoon had an empty box and no residue labels (#1362)"
area: wx-viewer
paths: [src/inv/moiv/ChemOctreeNode.C, src/inv/moiv/ChemDisplay.C, src/inv/moiv/ChemDisplayText.C, src/viz/sgcommands/SGContainer.C]
issues: [1362]
---
Every GLRender, `ChemDisplay` gets the atoms, bonds, residues and labels to draw from `octreenode->getIndexes`, which walks an octree built by `ChemOctreeNode::build`. Its root box used to be sized from `chemDisplay->atomIndex` alone. `SGContainer::touchChemDisplay` leaves hidden atoms out of `atomIndex`, and a residue-only style (Cartoon, the ribbons) hides all of them, so the box came from `FLT_MAX`/`-FLT_MAX`: centre -inf, half-size inf, NaN child boxes. `nodeContains` is then false for every residue, nothing reaches `vnormalResidueLabelIndex`, and `renderResidueLabels` draws nothing. The Cartoon tubes still drew because the schematic path does not use the octree. `build` now takes in each residue's CA (or centre) from `residueIndex` and `residueLabelIndex`. Anything else filed into the octree by a position must be inside that box as well. `tests/apps/residue_label_colour_test.py` checks Cartoon with labels off and on.
