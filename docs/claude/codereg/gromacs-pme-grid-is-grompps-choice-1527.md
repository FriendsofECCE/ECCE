---
type: pitfall
title: The PME grid in an MD task is NWChem's; GROMACS inputs never carry it
area: codereg
paths: [scripts/parsers/md.gmxtask, src/wxgui/mdtools/MDEdBase.C, src/tdat/nwmdtask/InteractionModel.C]
issues: [1527, 1507]
---
Every MD editor calls `InteractionModel::setDefaultGrid`, which guesses a grid from the
structure of the moment (one point per Å or better). For GROMACS the field is hidden, and the
structure may be the protein without its water, so the guess is too coarse for the real box.
`md.gmxtask` therefore ignores `GridDimensions`, in stored tasks too, and grompp picks the grid
from `fourierspacing`. Don't write it again without a visible field.
