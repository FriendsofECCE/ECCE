---
type: pitfall
title: "ChemDisplay's cached SoSF members are not initialised; one compared before it was set left the Cartoon cylinder NULL (#1427)"
area: wx-viewer
paths: [src/inv/moiv/ChemDisplay.C, src/inv/moiv/ChemDisplayResidues.C, include/inv/ChemKit/ChemDisplay.H, tests/apps/cartoon_twice_test.py]
issues: [1427]
---
ChemDisplay keeps copies of ChemDisplayParam values in plain `SoSFFloat`/`SoSFInt32` members (not fields: no `SO_NODE_ADD_FIELD`), and a plain Coin single-value field is not initialised by its constructor. `setupSchematic` built `schematicUnitCylinder` only when `schematicCylinderComplexity` differed from the param's value. A ChemDisplay in fresh heap memory reads 0 there, so the first Cartoon worked; after another style freed the first Cartoon's ChemDisplay, a new one could reuse that block, read the old 0.7, skip the build, and `renderSchematicCylinders` crashed in `beginCylinders(..., NULL)`. The constructor now sets the cache to -1 and `setupSchematic` also builds the cylinder when it is NULL. Any new cache compared before it is first assigned needs an initial value in the constructor. `tests/apps/cartoon_twice_test.py` runs Cartoon, Stick, black background, Cartoon on 1IEP.
