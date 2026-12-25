---
type: rule
title: "Bonds from distances: H2, Li2 and LiH have rules of their own; H2+, ion pairs and structures with a lattice get no bond from them"
area: wx-viewer
paths: [src/tdat/chemistry/Fragment.C, src/dsm/edsiimpl/StoredCalcCopy.C, tests/tdat/covalent_bonds_test.C, data/client/config/AtomicElements]
issues: []
---
`Fragment::addCovalentBonds` bonds two atoms within (radius x tolerance) summed,
from `AtomicElements` or the user's `AtomicRadii`. On top of that:

- H-H is left out of the general loop and done last: at most 0.88 Å (the same
  sum), neither H bonded to anything else, and each the only H within reach of
  the other. So water contacts, H + H2 and H3+ get none; nor does H2+ (1.06 Å).
- Alkali radii in the table suit ions (Li 0.60, Na 0.95). Li, Na and K with
  each other or with H use covalent radii only when the structure is just those
  two atoms.
- Neither applies with a lattice: crystals and MD boxes are as before. The H2 in
  the hydrogen burning example therefore has no bond from the distances.
- Ion pairs follow the general rule, whose limit for LiF is 1.584 Å: the LiF
  example at 1.554 Å has a bond, the one at 1.587 Å has none.

A stored example is not refreshed when `Parameters/` differs from the user's
copy. `StoredCalcCopy` makes one exception, `onlyBondMissing`: two atoms, no bond
before, one now. Another change of bonds in the shipped examples needs its own.
