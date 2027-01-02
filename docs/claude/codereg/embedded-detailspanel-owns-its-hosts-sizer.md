---
type: pitfall
title: "An embedded DetailsPanel sets its host's sizer itself: never add it to the host's sizer again"
area: codereg
paths: [src/wxgui/details/DetailsPanel.cpp, src/wxgui/mdtools/GromacsRunControl.C, src/wxgui/mdtools/GromacsPreparePack.C, src/apps/calced/SetupArea.C]
issues: [1483]
---
`DetailsPanel(host, model, onClose, onLayout)` with an `onClose` is embedded:
`buildFooter` calls `host->SetSizer()` with the panel and its footer in it,
replacing any sizer the host had. Give it a fresh, sizer-less `wxPanel` as
host (SetupArea, GromacsPreparePack) and add that host to your layout.

Adding the panel to the host's sizer as well puts it in that sizer twice,
both with proportion 1: it is drawn in the second slot, so the upper half
of the page stays empty and a tall panel starts below the fold (the GROMACS
Run control page of Equilibrate/Dynamics looked blank).

In a wxScrolledWindow page, `onLayout` should call `FitInside()` on the page:
`Layout()` alone keeps the virtual height of the rows a run type has hidden.
ctest `launch_md_runcontrol_layout` checks the Run control page.
