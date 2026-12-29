---
type: pitfall
title: "GTK3 aborts in gtktextbtree.c when a multi-line wxTextCtrl changes during layout (#1594)"
area: wx-viewer
section: "wxWidgets 3.2/GTK3, the 3D viewer, and C++ pitfalls"
paths: ["src/apps/builder/DensityProfilePanel.C", "src/apps/builder/PropertyPanel.C"]
issues: [1594]
---
`Gtk:ERROR:gtktextbtree.c:1518:_gtk_text_btree_find_line_top: assertion
failed: (iter->next != NULL)` is an abort (exit 134), not a warning: a
GtkTextView looked up a b-tree line that its buffer no longer holds. It
comes from changing the buffer (`SetValue`, `AppendText`, `Clear`) while
GTK is laying out or drawing that view, or from a nested event loop
(a progress dialog's `Update()`/Yield) that runs in the middle of it.

A property panel is built lazily inside `PropertyPanel::Show()`, which
wxAUI calls from `wxAuiManager::Update()` while the pane is not yet laid
out. The Density Profile panel's note was written there (the "Computing
along the line..." message from `startJob`) and again when the worker's
result came back, sometimes inside the progress dialog's Yield. Its
note is now written only through `setText()`, which keeps the latest
text and applies it from the next idle turn with `ChangeValue`, or after
the dialog's `Update()` returns.

Symptom in tests: `apps_property_list_click` dies about 1 in 3-5 runs on
the click that first opens Density Profile; `apps_panel_layouts` and
`apps_property_width` then report missing metrics. Any other panel that
writes a multi-line text control from `build()` or from a worker's
result should defer it the same way.
