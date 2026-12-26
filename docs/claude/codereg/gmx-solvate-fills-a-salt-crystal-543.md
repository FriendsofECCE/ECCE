---
type: pitfall
title: gmx solvate puts water between the ions of a salt crystal
area: codereg
paths: [scripts/gensub, scripts/parsers/gmx_box.py]
issues: [543]
---
The centre of eight ions is 0.27 nm from each in KCl (0.24 nm in NaCl), more than
the radii of `gmx solvate` ask for (K has none in its table and gets 0.105 nm). A 5 × 4 × 4
crystal of KCl got 73 waters inside, NaCl 15, and they stay
there after minimisation. The job script removes every water whose O lies in the crystal's
own box (`GAP` from the walls) before it counts the waters for the topology.
