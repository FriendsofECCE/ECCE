---
type: rule
title: "A panel note is labelled lines with the detail in tooltips, and both need a script hook (#1417)"
area: wx-viewer
paths:
  - src/apps/builder/EnsemblePropertyPanel.C
  - include/dock/ResidueContacts.H
  - tests/apps/vina_viewer_test.py
issues:
  - 1417
  - 1406
---

A note under a table is read in a dock-wide column, where a paragraph of a
count, a legend and three caveats cannot be scanned: the Poses note was one
such paragraph. The shape to use instead is one `wxStaticText` per fact,
labelled (`RMSD to input:`, `Contacts of pose 3:`, `Marks:`, `Hydrogens:`,
`Salt bridges:`), with the sentence that explains it in that line's tooltip,
and a caveat that does not apply hidden rather than left as an empty line.

Two things this breaks if they are not kept:

- The line text must still be reachable from the script hook. `poses refnote`
  joins the shown lines with ` | ` (a label is rewritten by `Wrap()`, so the
  newlines it inserted are taken back out first), which keeps `Contacts of
  pose <rank>` verbatim for the #1406 check that the note follows the
  selection.
- The tooltips need a hook of their own (`poses refnotetips`,
  `<label>=<tooltip>`). Without it a test cannot tell an explanation that was
  moved into a tooltip from one that was deleted, and the panel passes either
  way.

Short forms for a labelled line go in beside the long ones rather than
replacing them: `ResidueContacts::hydrogenShort`/`saltBridgeShort` are new,
because `hydrogenLegend`/`saltBridgeLegend` still feed the table's own
tooltip and the `poses contacts` hook, which want the full sentence.
