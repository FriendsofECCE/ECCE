---
type: pitfall
title: "A seed hides menu items on GTK but removes them on Windows/macOS: Check/Enable by id or FindMenuItem label must be guarded (#953)"
area: wx-viewer
paths: [src/wxgui/ewxClasses/SeedMenus.C, include/wxgui/SeedMenus.H, src/apps/builder/Builder.C]
issues: [953]
---
wx has no "hide" for a menu item. `SeedMenus::apply` hides the GtkWidget on
GTK, so `FindItem(id)`, `Check(id)` and `Enable(id)` keep working there. On
Windows and macOS it deletes the item instead, and then
`wxMenu::Check(id)`, `wxMenuBar::Enable(id)` or
`bar->Check(bar->FindMenuItem("Tools", label))` on that item hit a wx assert
(a dialog in release builds, since wxDEBUG_LEVEL is 1). Linux tests never
see it.

Any code that checks or enables an item that a seed group can hide (a
`menu` line in `data/client/config/seeds.txt`) goes through
`SeedMenus::check/enable`, which do nothing when the item is not there.
Builder's tool panels, Residue Table, Select Backbone/Side Chains, Docking
Box and Command Line are converted. When you add a `menu` glob to seeds.txt,
grep the frame that owns that label for direct `Check(`/`Enable(` calls.
`wxUpdateUIEvent` handlers are safe: they run only for items that exist.
