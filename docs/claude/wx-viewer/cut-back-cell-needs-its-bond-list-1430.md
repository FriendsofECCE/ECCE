---
type: pitfall
title: "SGFragment draws from a cached bond list; whoever removes atoms must rebuild it before touchChemDisplay"
area: wx-viewer
paths: ["src/viz/sgcommands/SGFragment.C", "src/viz/sgcommands/SGContainer.C", "src/tdat/chemistry/Fragment.C", "src/viz/propsgcommands/GTStepCmd.C", "src/apps/builder/GeomTracePropertyPanel.C"]
issues: [1430]
---
`SGFragment::numBonds/getBondFrom/getBondTo` read `p_bondIndices`, which only
`touchNumbers()` rebuilds. `deleteAllBonds`, `addCovalentBonds` and
`deleteAtom` do not. `SGContainer::touchChemDisplay` uses those indices to
write into a `vector<bool>` with one entry per atom, so a stale list writes
past its end and corrupts the heap.

The geometry trace did this on a replicated cell: it cuts the block back to
one cell (`resize`) and `GTStepCmd` then redraws. `SGFragment::resize` now
rebuilds the list itself; after any other removal of atoms call
`touchNumbers()` before `touchChemDisplay()`.

A small cell hides the fault: the array is allocated in words of 64 atoms, so
2 atoms replicated to 16 give no invalid write even under valgrind. Test with
more than 64 atoms in the block (`tests/viz/trace_replicated_test.C`: 216).
