---
type: map
title: "OptionsFold: the shared 'Options' fold of a property panel, and why it measures its own height"
area: wx-viewer
paths: [include/wxgui/OptionsFold.H, src/wxgui/wxtools/OptionsFold.C, src/apps/builder/ScanPanel.C, src/apps/builder/IRCPanel.C, src/wxgui/wxdialogs/DiffractionDialog.C]
issues: [1232, 1223]
---
Use `OptionsFold` for a new "Options" fold. Density Profile, OPDOS, Density Map
and MO Diagram each have their own older copy of the idea.

- The controls' parent is the fold, not the panel. Command events still reach
  the panel's `Bind(..., ID)`, but code that walks the panel's direct children
  no longer sees them.
- Call `start(plot)` last in the panel's set-up: it restores the saved state,
  and `fill()` must have shown or hidden the controls. Call `refit()` whenever
  controls inside appear or disappear; `Layout()` of the panel does not
  re-measure the fold.
- Pass the style of the neighbouring buttons (`wxBU_EXACTFIT` or none) as
  `buttonStyle`: on GTK a standard button is 34 px high and an exact-fit one
  26, with or without the arrow, and the clip test reports the mixed row.
- A wxWrapSizer reports a minimum height for the width it last had, and inside
  a scrolled window that width includes the scrollbar. The fold therefore lays
  its sizer out at the real width, takes the lowest edge, and overrides
  `Layout()` to use the client width.
- `wxSizer::Show(sizer, true)` shows every item below it: show a group first
  and hide its unused rows afterwards.
- A label that must wrap is re-wrapped from the panel's width (`onWidth`), never
  from its own size event (#1246).
- Hooks: `paneoptions open|close|state PANEL`, `paneoptions layout W H PANEL`.
