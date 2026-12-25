# The Density Map

The Density Map draws the electron density, or one molecular orbital, as
contour lines on a flat slice through the molecule. It is calculated from the
orbital coefficients and the basis set stored with the calculation, so it
works for every code whose orbitals ECCE reads. Open it from the
**Properties** list, beside the **MOs** panel. It needs a calculation that has
orbitals.

For a relaxed scan or an IRC the map belongs to the last computed point. For
ECCE-QM it follows the point selected in the **Relaxed Scan** or **IRC Path**
panel instead, and a note at the top of the panel names the point. An ORCA
IRC has orbitals at the TS point only.

For an ORCA or Gaussian 16 relaxed scan, these views follow the selected scan point when
its orbitals are available. Select a row in **Relaxed Scan**; the note names
the point used for the orbitals and density. If an older calculation has
only the final orbitals, the views retain the last computed point and say so.
Import the output again if it contains orbitals for every point; otherwise
rerun the scan with ECCE's generated input.

While the panel is open, the slice is drawn in the 3-D view as a translucent
square, so you can see where it cuts the molecule. The square follows every
change you make. It disappears when you close the panel.

## Show

The map starts at the highest occupied orbital (HOMO). In a low panel the list
of contour values names only some of the lines; all of them are drawn.

- **Total density**: the sum over all occupied orbitals, in electrons per
  bohr³.
- **One orbital**: the orbital chosen in the **MOs** panel. Select another
  orbital there and the map follows. The **MO** box beside it holds the same
  number; use it or the arrows to step through the orbitals. For an
  unrestricted calculation a second box chooses alpha or beta. The same
  orbital is drawn as a surface in the 3-D view (see below).
- **Sum of the degenerate set**: some orbitals come in sets with the same
  energy, such as the two π orbitals of N₂ or CO. Any mixture of the members
  is an equally good answer, so **One orbital** shows one arbitrary member of
  the set, and the map says which one. The sum |ψ₁|² + |ψ₂|² of all members
  does not depend on that choice, has no signs, and for a linear molecule is
  the same all the way around the axis. For an orbital that is alone at its
  energy the map says "not degenerate" and shows that orbital squared. Orbitals count as degenerate when
  their energies agree to 0.000015 hartree, the same limit the MO diagram uses.

### Show each orbital in 3-D

With **One orbital**, each orbital you step to is also drawn as a surface in
the 3-D view, so that the map and the three-dimensional shape change together.
The surface has the colours of the **MOs** panel, replaces the one before it,
and the orbital is selected in the MOs table. The MOs panel need not be open.
You can step on while a slow surface is computed; only the last orbital is
drawn. For a large molecule the map is coarse while you step and gets its full
grid when you stop.

Untick **Show each orbital in 3-D** (under **Options**, remembered) to change
only the map. If the MOs panel is closed, this also hides the surface. If
**Show surface** is unticked in the MOs panel, stepping selects the orbital
there without drawing it; tick **Show each orbital in 3-D** again to draw it.

**Total density** and **Sum of the degenerate set** have no orbital in the 3-D
view. If the MOs panel is closed, the orbital goes away when you choose one of
them or close the map, and a panel that showed something in the 3-D view before
gets it back. When you open the map again with **One orbital**, its orbital is
drawn again. At another point of a scan or an IRC the same orbital stays
selected.

Only the map changes, and the status line says why, when

- a vibration, trajectory, scan or IRC path is playing, or a vibration is paused;
- the MOs panel is set to a surface, such as an electrostatic potential map
  (open **MOs** in the Properties list to go back to orbitals);
- the MOs panel lists localised orbitals (choose the type **MO** there).

## Plane

The slice is flat. Choose how it is placed.

- **Molecular plane**: the best-fit plane through all the atoms, for a flat
  molecule. Benzene gives the ring plane. A linear molecule has no single
  plane; the map is then drawn on a plane that contains the axis. This is
  where the map starts for a flat or linear molecule, a diatomic included;
  a single atom starts on **This view**.
  For a molecule that is not flat this starts on the best-fit plane.
- **Through three atoms A, B, C**: the plane through the three atoms you
  choose. Use it for a molecule that is not flat. For ammonia, choose H–N–H to
  see an orbital in the plane of two N–H bonds.
- **Containing the line A–B, ⊥ molecular plane**: the plane that holds the
  straight line between atoms A and B and stands upright on the molecular
  plane. For ethene, choose the two carbons: the slice goes through the C=C
  bond and shows the lobes of the π orbital above and below the molecule.
  A and B can be any pair, not only bonded ones: in benzene, C1 and C3 give a
  slice across the ring along a chord. B starts as an atom bonded to A, and
  atoms that are not bonded to A are marked "(not bonded)" in the list. This
  entry uses the best-fit molecular plane for a non-planar molecule. For a
  linear molecule it is the plane through the axis turned by 90 degrees from
  the first one.
  When the orbital is zero all over the plane (one of a pair of π orbitals
  lies across the plane that was drawn, or any π orbital in the molecular
  plane), the message under the map says that the orbital has a nodal plane
  there, and a button **Show the perpendicular plane** switches to the other
  plane.
- **This view (parallel to the screen)**: the plane parallel to the screen
  through the centre of the molecule, as the 3-D view is now. Choosing it
  takes the view at once. Rotate the molecule in the 3-D view and press
  **Update from view** to take the new view. The plane is stored, not the
  view: it stays where it was when you rotate again.

### Principal planes

For a non-planar cage or cluster, **Molecular plane** offers three principal
planes through the unweighted centroid of all atoms. The choice lists their
RMS out-of-plane distances in Å, from **1: best fit** (smallest distance) to
3 (largest). These planes follow the principal axes of the atomic positions;
they need not be mirror planes. Flat molecules retain their molecular plane.
The command-line tool accepts `--plane principal1`, `principal2`, or `principal3`.

### Picking atoms in the 3-D view

You do not need the lists. Select three atoms in the 3-D view (Shift-click
adds to the selection) and the plane through them is used; select two atoms
and the plane containing their line is used. The A, B and C lists follow your
picks and can also be used from the keyboard.

## Offset

The Offset row is under **Options**. The slider moves the plane along its own normal, away from the atoms, by up to
5 Å either way. Type a distance in the box beside the slider for a value to
0.01 Å, press Enter, or press **Reset** (on the MO line) to return to zero. The caption names
the distance, for example "0.8 Å above plane through C1, C2, C3". The sign
follows the plane's normal; the other side is "below". Choosing a different
plane sets the offset back to zero.

While you drag the slider the map is drawn on a coarse grid, and on a full
grid when you let go. A large molecule can take a moment; a progress bar
appears if so.

The mouse wheel zooms the map about the pointer, with the same contour
levels as the whole plane. While you zoom the map is drawn on a coarse grid;
when the wheel rests for a moment the full grid follows, with its progress in
the line under the map. Dragging with the right mouse button moves a zoomed
map within the plane. **Reset** (next to **Options**, greyed out until the zoom or the offset
differs from its default) shows the whole plane at offset 0 again; a double-click on
the map resets the zoom only. When the panel is too short for all its rows, it scrolls
and the map keeps a minimum height.

An example: for benzene, the **Molecular plane** with an offset of 0.8 Å shows
the density of the π electrons above the ring.

## Reading the map

- The axes show distance in the plane in ångström. The window is the extent of
  the atoms plus 1.5 Å.
- A molecule more than about twice as long as it is wide is drawn with its long
  axis along the longer side of the panel. In an upright panel the map is then
  turned by 90° (one axis counts downwards from left to right) and the key is a
  row under the map. **This view** is never turned: it keeps the directions of
  the screen.
- The field is calculated on a grid of points 0.05 Å apart (0.1 Å for more than
  20 atoms). Near the nuclei, where it changes fast, ECCE adds points up to
  eight times closer, so the contours of a core orbital and of the density at a
  heavy atom are smooth. The exported CSV file has the points of the grid only.
- The tick marks are 1, 2, 5 or 10 Å apart, depending on the scale.
- Atoms lying in the plane are black and labelled. Atoms off the plane are
  faint; every atom within 1.5 Å of the plane is labelled, in every plane
  including the one parallel to the screen and after an offset; an atom off the
  plane also gives its distance from it, as "H12 (0.9 Å)". The atoms you picked
  for the plane have a ring and a bold name. Atoms that fall
  on the same point of the map, one behind the other, have their labels stacked.
  Where the names would run into each other, some are left out, those of
  hydrogen atoms first; zoom in to see them.
- **Total density** and the degenerate sum use one colour scale, from dark
  purple to green. The first contour is 0.001 and each next contour is double
  the last. The legend lists every level drawn, with the highest value in the
  map.
- **One orbital** uses solid blue lines for positive values and dashed
  vermilion lines for negative values, so the sign survives a black-and-white
  printout. Levels start at ±0.02 and double. A node, where the orbital
  changes sign, is where the two colours meet.
- When the fixed levels (0.001 for a density, ±0.02 for an orbital, each
  double the last) would give fewer than three contours, as for a core orbital
  or a plane that cuts the orbital where it is weak, the levels are taken from
  the plane's own maximum instead: the maximum divided by 2, 4, 8 and so on.
  The legend then says "levels scaled to the plane's max".
- The caption above the buttons names the quantity, the orbital with its
  energy and occupation, which member of a degenerate set it is, the plane
  and the offset.

## Difference from fragments

**Difference...** (with **Total density**) shows how the density of a complex
differs from the densities of its parts: the density of this calculation minus
the densities of the fragments you tick. A fragment is another calculation in
the same folder (or a sibling folder) of some of the same atoms, at the same
positions, with the same basis set and method; a hydrogen-bonded dimer minus the
two monomers, each calculated at its geometry in the dimer. Each density is
evaluated from that calculation's own orbitals and basis set.

The map is filled: blue where density is gained, red where it is lost, white
where it is unchanged, with the colour bar at the right. Full colour is at the
value given there, the 99th percentile of the values in the plane, so the
peaks at the nuclei do not wash out the region between the molecules; the
status line repeats it. The integral of the difference over all space is the
electron count of the complex minus those of the fragments, zero for neutral
fragments.

A fragment atom must lie within 0.05 Å of an atom of the same element in
this calculation, and no atom may belong to two fragments; otherwise the panel
says which atom does not match. Tick nothing and press OK to return to the
plain density. The **Density Profile** has the same button, under **Options**.

## Export

The exports, **Difference...** and the plane controls are under **Options** above the map.
**Fill** (under **Options**, remembered) colours the plane between the contour lines on a logarithmic scale from the outermost level: blue and orange for the two signs of an orbital, viridis for a density; the lines stay on top and the key gains a colour bar. The exports show it too.
**Export .png...** saves the picture as drawn; it offers the folder you used last
(the first time your documents folder) and a name made of the calculation and the
panel, as every export of the Viewer does. **Export .csv...** saves every
grid value: the position in the plane, the Cartesian position, and the value,
with the plane and the offset in the header.
