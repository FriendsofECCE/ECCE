---
type: pitfall
title: "Calculation Editor: MODIFIED after opening means \"make the input file\", not an edit; ask before closing only on hasUnsavedEdits() (#1291)"
area: codereg
paths: [src/apps/calced/CalcEd.C, src/apps/calced/CalcEd.H, tests/apps/close_asks_test.py]
issues: [1291]
---
`CalcEd::doSetContext` calls `enableSave()` for a new or duplicated
calculation, a changed structure or basis set, and converted memory units, so
that Save and Launch write the deck. `getEditStatus() == MODIFIED` is therefore
true with nothing edited, and closing asked to save changes the user never made
(under Quit ECCE: a second question).

- `p_markedOnOpen` is set at the end of `setContext`; every later
  `setEditStatus`/`enableSave` clears it. Questions about losing work use
  `hasUnsavedEdits()`; Save, Launch and the preview keep using MODIFIED.
- The details' defaults arrive later from their dialog processes and use
  `enableSaveForDefaults()`, which keeps the mark. New automatic marking after
  opening must do the same.
- Opening with another code than the stored one is the user's choice and asks.
