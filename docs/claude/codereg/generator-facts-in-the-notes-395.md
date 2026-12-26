---
type: map
title: "A generator's fact line reaches the Calculation Editor's notes: ai.<code> fact: text (#395)"
area: codereg
paths: ["src/dsm/edsiimpl/DeckWriter.C", "src/apps/calced/CalcEd.C", "scripts/parsers/ai.qe"]
issues: [395, 349]
---
Four kinds of line on the generator's stderr, all parsed in `DeckWriter::generate`:
- `ai.<code> warning [anchor]: text` and `ai.<code> note [anchor]: text` go to Verify;
- `ai.<code> fact: text` goes to the Notes row. It is no problem, so it must not change the
  Verify lamp or the "generated with warnings" message;
- `ai.<code> hint [key]: text` goes to the details dialogs (#349): kept in the `inputhints`
  property, written by `CalcEd::writeHints` to each dialog's `hints` file, shown by
  `filenote file=hints key=<key>`. A hint is display only: the dialog never sets a value from it.
  `hint [key-value]: numbers` is what `compare=` of the `filenote` hides the hint by (dlg-grammar.md).

Facts are kept in the `inputfacts` property, the code's name on the first line, so that they are
hidden when another code is chosen. They describe the last input file, not unsaved changes.
A generator must not fail for a fact: `ai.qe` says nothing when a pseudopotential cannot be read.
