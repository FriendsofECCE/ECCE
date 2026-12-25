---
type: map
title: "Starting guess from fragments (ORCA, Gaussian 16) and the spin per atom that shows whether it worked (#252)"
area: codereg
paths: [scripts/parsers/cpfrag.py, scripts/parsers/ai.orca, scripts/parsers/ai.gauss16, scripts/parsers/orca.mulliken, scripts/parsers/gaussian-16.mulliken, scripts/parsers/gaussian-16.s2, scripts/codereg/orcatheory.dlg, scripts/codereg/ged16theory.dlg]
issues: [252]
---
`cpfrag.fragmentGuess` turns the `.frag` file into signed fragment states for
both generators. The molecule's own charge and multiplicity stay the state
asked for; anything that does not fit is an `ai.<code> note [anchor]: ...`
line, the only form `DeckWriter::generate` passes on to Verify (a plain
`ai.<code>: ...` line is dropped).

`[MULLIKEN][SPINMOM]` is one `.desc` entry: the charge and the spin stand in
one table, and the monitor gives a table to one entry only. A closed-shell
table has no second column, so the script writes no `SPINMOM`.
Gaussian's `S2` is the value before annihilation, that of the orbitals used.
