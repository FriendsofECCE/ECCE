---
type: pitfall
title: An empty wxBitmapComboBox prints gtk_combo_box_text_insert Gtk-CRITICAL on wxGTK 3.2
area: wx-viewer
paths: [src/apps/organizer/DockSetupDialog.C, src/wxgui/wxdialogs/SaveExperimentAsDialog.C]
issues: [1400]
---
wxGTK 3.2 measures a wxBitmapComboBox that has no items through
`gtk_combo_box_text_insert()`, but the widget is built on its own model, not a
GtkComboBoxText, so each empty combo prints one
`Gtk-CRITICAL ... assertion 'GTK_IS_COMBO_BOX_TEXT (combo_box)' failed` when it
is created. Nothing visible goes wrong, so it shows up only as stderr noise.

Create the combo with one placeholder item (e.g. "(choose)") and let the code
that fills it replace the items, as DockSetupDialog and SaveExperimentAsDialog
do. Code that maps a selection to a data row must then treat index 0 as "no
choice" and bounds-check against its own list, which may still be empty.
tests/apps/dock_setup_open_test.py fails on any `-CRITICAL` line in the log.
