---
type: pitfall
title: "Layout() of an outer sizer does not lay out a child panel that keeps its size (#564)"
area: wx-viewer
paths: [src/apps/calced/CalcEd.C]
issues: [564]
---
A panel with a sizer of its own is laid out by its size event. If the outer
layout leaves its size as it was, none comes, and a new label or a button just
shown stays without a place until the window is resized. The Calculation
Editor's Chemical System and Basis Set boxes are such panels (they carry the
red outline): use `CalcEd::layoutBoxes()`, not `mainSizer()->Layout()`, after
changing what they show. Script command `basisfits`; test
`tests/apps/calced_basis_box_test.py`.
