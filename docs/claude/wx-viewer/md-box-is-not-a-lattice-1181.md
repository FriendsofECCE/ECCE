---
type: pitfall
title: "The box of an MD frame is drawn by the unit cell's node but is not a lattice (#1181)"
area: wx-viewer
paths: [src/viz/propsgcommands/GTStepCmd.C, src/viz/sgcommands/SGContainer.C, include/viz/SGContainer.H, src/apps/builder/PBC.C]
issues: [1181]
---
A lattice on the fragment also turns on replication, folding, periodic bonds,
compact wrapping and saving. A run that made its box around a structure
without a cell therefore keeps `getLattice()` null; `GTStepCmd` gives the
frame's LATTICEVEC to `SGContainer::setFrameBox`, which draws it in the
`lattice` node under `latticeswitch`.

- Only the first frame turns the switch on, so Show Lattice off stays off.
- It goes with `NewFragmentCmd`, `ShowFragCmd` and as soon as the structure
  gets a lattice (`touchLattice`). Code that puts other coordinates in the
  scene has to call `setFrameBox(0)`.
- It is not centred on the atoms: the parser scripts store frames with the box
  from (0,0,0) (`tests/md/box_test.py`). A new code's must too.
- The Periodic Builder's fields stay disabled with it, all but Show Lattice
  (`PBC::onlyShowLattice`). wx ignores a control of a disabled parent, so the
  panel itself is enabled and its other children are not.
