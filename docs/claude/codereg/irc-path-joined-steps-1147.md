---
type: map
title: "IRC Path, several IRCs joined to one path (#1147): where the pieces are"
area: codereg
paths: [src/apps/builder/IRCJoin.H, src/apps/builder/IRCPanel.C, src/apps/builder/BuilderScript.C, tests/plots/irc_join_test.C, tests/apps/irc_join_test.py]
issues: [1147]
---
`IRCJoin.H` has no wx: `start`/`add`/`removeLast` on a `Joined`; the panel
keeps `p_joined` and rebuilds plot, table and marks from it (`fill`).
- A step is turned round (`reversedStep`) when its end meets the path's end;
  atoms are paired by element, then fitted from point to point, so there is no
  jump at a junction. A gap (energy > 0.002 Eh or fit > 0.2 A) is refused
  unless accepted, the panel asks, the script says `gap`.
- `add` marks the shared point "Intermediate" and `names` calls the last
  point "Product" on every call, so `removeLast` only blanks the mark.
- Steps are read with `readStep`, which uses `ircFrameMap` (Gaussian: no TS
  structure; ORCA and ECCE-QM: one per point). A Gaussian TS point therefore
  has no structure on a joined path either.
- MO following is disabled on a joined path (orbitals are per calculation).
- A joined path with one step left (after Remove last step) still shows the
  Step column; it is not turned back into a single-calculation panel.
- Script: `ircadd`, `ircremove`, `ircpng`, and `steps=`/`marks=` on `ircpath`.
