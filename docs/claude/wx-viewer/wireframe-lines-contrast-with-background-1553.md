---
type: pitfall
title: "Wireframe lines are unlit: a colour as light as the background vanishes (#1553)"
area: wx-viewer
paths: [src/inv/moiv/ChemDisplayWireframe.C, tests/apps/bond_cylinders_test.py]
issues: [1553]
---
Wireframe and Ball And Wireframe bonds are `GL_LINES` with lighting off,
half in each atom's colour. On the white background a white hydrogen half
is background-coloured, so a C-H bond showed as a grey stub at the carbon
and a whole molecule could look broken. Users who saved Ball And Wireframe
(the old default, kept in the viewer's ini) see it on every structure.

`wfColor` in `ChemDisplayWireframe.C` (all line colours of that file go
through it) moves a colour within 0.3 luminance of `GL_COLOR_CLEAR_VALUE`
to exactly 0.3 away, only while `renderBondsAsWireframe` draws. Lit
geometry (sticks, balls) does not need it: shading keeps it visible.
`tests/apps/bond_cylinders_test.py` compares the drawn extent of
Wireframe with Stick on white.
