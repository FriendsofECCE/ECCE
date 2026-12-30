---
type: pitfall
title: "A plot hidden by its own size handler escapes PlotRoom's floors for good"
area: wx-viewer
paths: ["src/apps/builder/NModePanel.C", "src/apps/builder/PlotRoom.C", "src/apps/builder/PropertyPanel.C", "tests/apps/nmode_fit_table_test.py"]
issues: [1568, 1225]
---
`PlotRoom::plots()` finds only shown `PlotWindow`s, and only those get the
least height that makes a `PropertyPanel` scroll. The Vibrational Frequencies
pane used to hide its spectrum below 110 px; once hidden in a low panel, no
floor was raised, the pane never grew past 110 px and the panel kept saying
"Not enough room for the spectrum" with no wavenumber in view.

Since #1568 the panel decides from the height the other controls leave
(`NModePanel::spectrumFits()`, which skips the plot's own slot because the
floor would always fill it) and shows the Table with a one-line note instead;
the NMode/View preference is untouched, so the spectrum returns when the
panel grows. A clicked **Spectrum** (`p_insist`) is shown regardless, scrolled.
Any other panel that hides its plot when small has the same trap.
