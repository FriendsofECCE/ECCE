---
type: rule
title: "Wireframe: width follows the scale, joints are recorded points, fog is the wireframe's own (#1005)"
area: wx-viewer
paths: [src/inv/moiv/ChemDisplayWireframe.C]
issues: [1005]
---
`renderBondsAsWireframe` (both viewer builds; the file is ours in either)
- **Width.** The nominal `bondWireframeLineWidth` times the canvas scale times
  `clamp(px per A / 60, 0.6, 2)`, px per A from the view volume at the middle
  of the clip range; `ChemDisplayParam::lineWidthScale` is put back at the end.
- **Joints.** The ~40 drawing branches are plain `GL_LINES`; `glBegin`,
  `glColor3fv`, `glVertex3fv`, `glEnable`, `glDisable` are macro-wrapped in the
  file to record the line end points. After the bonds one smooth `GL_POINTS`
  of the line width is drawn per distinct (position, colour): about one per
  bonded atom, no more than 2 per bond (multiple bonds: their offset ends).
  No joints for stippled lines, for lines under 2 px, and above 40000 line
  vertices (20000 bonds): then the picture and cost are as before. A new
  branch that draws lines must use these names, not `GL_LINES` through other calls.
- **Depth cue.** Linear GL fog fitted to the depth of the atoms in the present
  view (`WireframeFog.H`, numbers in `WireframeDepth.H`): nearest atom 0 %,
  farthest 70 % when 12 A deep or more. Not to the clip range, which is much
  deeper than the molecule. Colour = `GL_COLOR_CLEAR_VALUE`, only when GL fog is
  not on (the Depth cueing toggle keeps its own), inside a push/pop of
  attributes, so other styles are unchanged.
- **Crystal waters** (an oxygen without bonds beside a molecule with bonds) are
  5 x 5 marks halfway to the background, faded like the bonds; ions and other
  lone atoms keep the 10 x 9 cross. moiv has no residue names of ECCE's.
- Not run here (no build on the day); check by eye: Wireframe and Ball And
  Wireframe at fit and zoomed in, white and black background, a protein.
