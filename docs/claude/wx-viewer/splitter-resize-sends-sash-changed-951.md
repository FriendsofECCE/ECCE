---
type: pitfall
title: "wxSplitterWindow sends SASH_POS_CHANGED for a resize too; save only a drag"
area: wx-viewer
paths: ["src/apps/organizer/SessionProjectContextPanel.C", "src/apps/organizer/WorkflowPanel.C", "tests/apps/workflow_test.py"]
issues: [951]
---
A window made too small for both panes moves the sash and sends
`wxEVT_SPLITTER_SASH_POS_CHANGED`, as a drag does: a handler that stores the
position then overwrites the user's. `wxEVT_SPLITTER_SASH_POS_CHANGING` comes
only from a drag; set a flag there and store only when it is set.

A panel's least height measured in its constructor is some pixels short under
GTK3 (controls not yet shown). Ask the sizer (`CalcMin`) when the limit is used,
as `WorkflowPanel::smallestHeight` does.
