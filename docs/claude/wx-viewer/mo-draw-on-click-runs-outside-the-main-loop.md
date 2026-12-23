---
type: pitfall
title: "MOs draw on click: the values come from threads that own all they touch; never yield inside a compute to let clicks through"
area: wx-viewer
paths: [src/apps/builder/MoPanel.C, src/apps/builder/VizPropertyPanel.C, src/viz/propsgcommands/ComputeMoCmd.C, tests/apps/mo_click_test.py]
issues: [1218]
---
- **`MoPanel::DrawJob`** holds the Evaluator, the grid and the result. The
  panel, calculation and scene may be destroyed while it runs; its destructor
  stops and joins. The result goes through the Compute path
  (`ComputeMoCmd::setField`), so there is still one place that builds a
  surface. Yielding inside `ComputeMoCmd` instead would let a close destroy
  the data under it; its progress dialog disables the window for that reason.
- **Only a calculation with a checked results.h5 goes this way.** Localised
  orbitals and calculations without the file (MOPAC, older ones) are drawn
  directly in the main loop, after the waiting clicks are merged, with the
  modal progress dialog when slow.
- **`setFocus(true)` on the panel that has the viewer calls its own
  `loseFocus()` first**, and `loseFocus()` drops the job: take the viewer
  before starting one.
- **`OnChildFocus` gives a clicked panel the viewer**, which would tick a box
  the user has just unticked; `staysHidden()` keeps it off.
- **`wxGrid::SetGridCursor` sends the same select event as a click**, while
  `SelectRow` sends none and leaves the cursor behind (arrow keys then start
  from the top row). `placeCursor()` moves it without drawing.
- **An emptied grid that gets rows again sends that event for row 0.**
  `rebuildTable()` holds `p_placingCursor` over the whole refill; otherwise
  opening MOs, or a scan point clicked, drew the HOMO and took the viewer.
- **A point change always removes the drawn surface** (`orbitalPointChanged`).
  If an orbital was drawn or asked for, `p_drawOnShow` stays set and `onIdle`
  draws the same orbital once the panel has the viewer and nothing plays.
  Not at once: `PlaybackControl::IsPlaying()` is false inside a tick (one-shot
  timer), and "Show MO while playing" puts its own orbital there first.
- **An unopened MOs panel's grid has five blank rows** (`CreateGrid(5, 5)`),
  so "no rows" does not mean "not filled yet": ask `needsInitialization()`.
  A point click used to fill the table without the note, and only the
  accidental draw above, which took the viewer, finished the opening.
- **The Builder script's `panel NAME` opened only Tools panels** and answered
  "no Tools menu item" for MOs or IRC Path, so tests read a panel that was
  never opened. It now opens property panels too; check its outcome.
