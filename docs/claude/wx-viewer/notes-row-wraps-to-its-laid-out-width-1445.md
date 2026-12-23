---
type: pitfall
title: "Text wrapped to a computed minimum width is cut off: the Calculation Editor's Notes row wraps in its size event and grows the window afterwards (#1445)"
area: wx-viewer
paths: ["src/apps/calced/CalcEd.C", "tests/apps/calced_notes_row_test.py"]
issues: [1445, 254]
---
A `wxStaticText` does not wrap to its sizer, and the sizer's `CalcMin()` is not
the width the row gets. `CalcEd::wrapNotes` wraps the note to the row's client
width in the panel's `wxEVT_SIZE`; the new height is applied after that layout
(`CallAfter`, `growForNotes`), and only when the height really changed.

- Do not call `refit()` from a size event: `SetSizeHints(this)` sets the window
  to its minimum size, so the user could not make it wider.
- The row's minimum width stays 1, so its text never widens the window; that is
  what keeps width -> wrap -> height from feeding back into the width.
- `p_notes->GetLabel()` holds the inserted line breaks; `p_notesText` is the note.

Test: `apps_calced_notes_row` (window and tab, GDK_SCALE 1 and 2).
