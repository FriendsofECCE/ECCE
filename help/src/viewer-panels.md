# Arranging the Viewer's panels

Each result the Viewer shows (Geometry Trace, Vibrations, MOs, Density Map,
Density Profile, spectra and the others) opens as a panel docked beside the
3-D view. Several panels have plots and tables that need more room than a
docked column gives, even on a 1920 × 1200 screen. Any panel can be taken out
of the Viewer into a window of its own, which you can make as large as you
like or move to a second screen.

On the Builder's **Structure** tab, **Build** and **Selection** are open from
the start. The **Atom Table**, the **Residue Table** (for a protein) and
**Symmetry** are caption bars: click the button on a bar to open or fold it.
What you leave open is open again the next time; **View > Reset layout**
brings the starting layout back.

## The direction you look from

A linear molecule (H₂, CO₂, acetylene) opens seen from its side, with its axis
across the picture. A flat molecule (water, formaldehyde, benzene) opens seen
from its face. Other molecules, crystals and anything over 200 atoms open in the usual view. **Reset View**
(the Home key) goes back to it. If you have stored a view with **Set the home
view**, that view is used instead and nothing is turned for you.

The three **Rotation** fields below the picture show the present view and turn
it: type a number and press Enter. **X** tips the picture about the horizontal
axis of the screen, **Y** turns it about the vertical axis, and **Z** turns it
in the plane of the screen. In versions up to 9.7.2, Y and Z were the other way
round: exchange the two numbers if you noted a view with an older version.

## Scrolling a panel

The mouse wheel scrolls the panel, also when the pointer is over a number, a
list or a slider. The value there does not change. To change it, click it and
type, drag the slider or use the arrows.

Lists and number fields in the other windows keep their values too, for example
**Theory** and **Runtype** in the Calculation Editor. An open list scrolls. Only
the Rotation fields below the 3-D view turn with the wheel.

## Symmetry

**Find** names the point group of the molecule and turns the molecule to the
axes of that group. It also finds I and Ih (C₆₀, B₁₂H₁₂²⁻) and groups with a
seven- to tenfold axis, such as D7h (cycloheptatrienyl cation), D8h and D8d
(uranocene) and D10h. **Clean** moves the atoms onto the exact symmetry.
An edit that breaks the symmetry sets the group to C1, and **Undo** brings it
back; moving or turning the whole molecule keeps it. Use **Find** after an edit.

**Find Irreduc. Frag.** keeps only the atoms that the symmetry cannot make from
each other, for example O and one H of water. **Gen. Molecule** adds the others
again. A calculation needs the whole molecule: with atoms left out, the
Calculation Editor says **Not ready** and no input file is written.

ECCE saves with the structure that only this part is drawn. Atoms added to the
part, for example by Paste, make it an ordinary structure in C1. Structures
saved before version 9.8 do not say it: if the Calculation Editor writes that
it uses the drawn atoms as the whole molecule, and atoms are missing, press
**Gen. Molecule**.

Some groups cannot be used everywhere:

- NWChem has no tables for D7h, D8d and most other groups with a sevenfold
  or higher axis. The calculation then runs without symmetry, and a message
  says so. NWChem runs Ih molecules in the lower group Th.
- Gaussian 16 finds the group itself when C2, C2v or C2h is chosen. A molecule
  of higher symmetry then runs in its full group.
- The MO diagram has no symmetry labels for D7h, D8h and D8d. It says so and
  is drawn without symmetry.

## Surfaces

The **Surfaces** entry under **Orbitals** in the **Properties** list opens
the whole-molecule surface views. Pick one in the drop-down, in this order:
**Density**, **Spin Density**, **ESP on Density**, **ELF**, **LOL**, **NCI**
(and **ESP on Density (atomic charges)** when atomic charges are available).
Only views supported by the calculation are offered; **Spin Density** needs
an open shell. Each view shows only its own settings (isovalue, and for NCI
the density cut-off) and then **Compute**; there is no orbital table and no
atom selection. (An orbital in the **MOs** entry needs no Compute: it is drawn
when its row is clicked. **HOMO** and **LUMO** mark the highest occupied and the
lowest empty one, for each spin by itself; a partly filled orbital counts as
occupied.) **Isovalue** is the value of the orbital or density on the
drawn surface, in atomic units: a smaller number gives a larger surface. For
an orbital, **Start at**, beside **Ignore |coef| <**, sets where each orbital's surface
starts: **90 %** (the default) is the surface that encloses 90 %
of the orbital's probability (90 % of the integral of |ψ|² over the grid),
computed again for every orbital and nearly independent of the grid spacing;
**0.05 au** is a fixed value, the same for every orbital. Choosing one moves the
drawn surface to it, and the choice holds for the next orbital. Type a number and press Enter, or use the slider. **Show surface** hides the surface without
discarding it. The orbital or density is computed on a grid of points 0.1 Å
apart around the molecule, fine enough that a small molecule's surface is
smooth. For a large molecule the spacing widens so that the grid stays under
2 million points (300 000 for localised orbitals and for calculations without
stored orbitals in results.h5, which are computed more slowly); a long computation shows a progress bar with **Cancel**.
**Define Grid...** sets a larger number of points per axis than that.

- **Density**: total electron density ρ(r). The surface encloses the region
  where ρ exceeds the isovalue, in atomic units. The surface starts at 0.9 times the
  smallest density at the midpoints of the bonds drawn, so every pair of
  bonded atoms is joined and atoms without a bond between them stay apart;
  a molecule with no bond drawn starts at 0.05 au. A value typed or set with
  the slider replaces it.
- **Spin Density**: ρ_α − ρ_β, showing where the unpaired electrons are.
  The two colours mark alpha and beta excess.
- **ESP on Density**: electrostatic potential on a density surface, with
  red negative (electron-rich) and blue positive.
- **ELF**: electron localisation function, 0 to 1; values near 1 mark
  localised pairs: bonds, lone pairs, core shells.
- **LOL**: localised orbital locator, 0 to 1; as ELF, with sharper
  separation between basins.
- **NCI**: reduced density gradient at low density, coloured by
  sign(λ2)ρ: blue hydrogen bonds and other attraction, green weak contacts
  with little density overlap, red steric repulsion.
- **Deformation density** and the **Fukui** functions: what bonding does to
  the density, and where the molecule takes up or gives away an electron.
  See [the density views](electron-density-views.md).
- **Molecular surface** and **Solvent-accessible surface**: the shape of
  the molecule as a neighbour sees it. They need no wavefunction, only the
  atoms, so every calculation offers them, also one that has not run. The
  molecular surface is the outline a ball of the probe radius cannot enter:
  atoms touching a ball rolled over them. The solvent-accessible surface is
  the path of the ball's centre, so it lies one probe radius further out.
  **Probe radius** is the size of that ball; the default 1.4 Å is a water
  molecule, and 0 Å gives the plain van der Waals surface. The text under
  the controls gives the area (Å²) and volume (Å³) of the surface drawn, and
  how much of the area is polar: on nitrogen, oxygen and the hydrogens bonded
  to them. The solvent-accessible area is the part of a molecule that a
  solvent molecule can touch, measured where the centre of the solvent
  molecule goes. It is used to estimate how well a molecule dissolves, and how
  much of it is hidden when a protein folds or two molecules bind. The radii of
  the atoms are ECCE's own, smaller than Bondi's for H, C, N and O, so compare
  with published areas only from `ecce-surface --radii bondi`. For a protein the
  grid is coarse and the area of the molecular surface comes out several % too
  small.
  The area is useful for solvation (what a solvent can reach), the volume
  for packing (how much room a molecule takes). The surface can be coloured
  by one colour, by element or by atomic charge, and is recomputed when the
  atoms move.
  For a crystal, the surface is that of the solid: the atoms of the cell and
  their neighbours in the next cells make it, only the part inside the cell is
  drawn, and the area and volume are per cell. In a close-packed solid such as
  a metal, a 1.4 Å ball cannot get between the atoms: there is no surface
  inside the cell, the solid fills it, and the panel says so. A smaller probe
  radius shows the gaps between the atoms.
  **Surface of** draws the surface of part of the structure: **all atoms**,
  **the selected atoms**, **all but the selected atoms** (a host without
  its guest, a surface without the molecule on it) or **the protein** (the
  amino and nucleic acid residues of a protein structure, without ligand,
  water and ions). The selected atoms are taken when you choose the entry:
  stepping through frames or clicking other atoms afterwards keeps the
  same part. **Use selection** takes the atoms selected now. The area and
  volume are those of the part alone, and the text says how many atoms it
  has. Tools > Receptor Surface is a separate surface for docking, with
  its own colourings.

The selected view's description appears below the controls and in the
drop-down's tooltip. The drop-down in **MOs** lists orbitals only.

**Density Map** and **Density Profile** remain under **Orbitals**. They plot
a plane or a line through chosen atoms; see [Density Map](density-map.md)
and [Density Profile](density-profile.md); [Density of States (OPDOS)](density-of-states-opdos.md) plots the density of states and the overlap population between two atom groups; [Band Structure](band-structure.md) plots the bands of a crystal along a path.

## Atomic charges

The **Charges** entry under **Orbitals** in the **Properties** list shows
one set of atomic charges at a time. **Method** at the top of the panel
lists the sets the calculation has (Mulliken, Löwdin, Hirshfeld, CM5, MBIS,
natural (NPA), AIM, APT, CHELPG, Merz-Kollman), plus the natural charges
ECCE computes on request when the stored orbitals allow it. The table,
the colouring of the atoms and **Assign Charges** below follow the method
chosen, and the entry opens on the method shown last. Bond orders and spin
moments are under **Population analysis**.

## Stress tensor of a periodic calculation

Open **Properties > Geometry > Stress Tensor** for a Quantum ESPRESSO or
ML potential result. The table shows the symmetric Cartesian tensor in
GPa, with **tension positive**, as ASE reports it. Quantum ESPRESSO's own
output has the opposite sign (compression positive; its P is the mean of the
diagonal), so its numbers appear here with the sign changed. One GPa is
10 kbar. CP2K stress ingestion is not available.

With a unit cell, three principal axes pass through the cell centre.
Each is a pair of arrows drawn outside the cell, starting at the cell face
the axis crosses so that atoms never hide them: **blue pointing away from the
cell for tension**, **vermillion pointing in towards the face for
compression**. Their lengths are proportional to the absolute principal
values on one common scale. The label at the outer end of each axis gives GPa
and kbar; for an axis pointing at you it stands beside the tip, not on it.
An exactly zero principal stress has no arrow. Degenerate principal values
have no unique directions within their shared eigenspace.

Below the table are pressure **p = −tr(σ)/3**, von Mises stress
**√[((σ₁−σ₂)²+(σ₂−σ₃)²+(σ₃−σ₁)²)/2]**, and maximum shear
**(σmax−σmin)/2**, all in GPa. Pressure also appears in kbar and agrees
with stored PRESSURE to the code's output rounding. The words about
shrinking and expanding use the normal stress **v·σ·v / |v|²** along each
cell vector a, b and c, including oblique cells. Tension indicates a tendency
to shrink on release, compression to expand; this is a qualitative stress
reading, not a prediction of strain without elastic constants.

**Show in viewer** hides or restores the arrows; closing the panel or
showing another result removes them. The tensor and arrows refer to the
**final geometry only**, including for vc-relax. The stress of each step is in
the Unit Cell panel and in Geometry Step Plots. A directional stress surface is
not available.

## A panel in its own window

- **Take a panel out:** drag its title bar (the grey bar with the panel's
  name) away from the Viewer and let go. The panel becomes a window of its
  own; resize it from its edges.
- **Dock it on a side:** drag the window back over the right-hand column of
  the Viewer and let go; it docks there, with a blue preview first. Over the
  top, left or bottom the window only moves. Hold **Ctrl** while dragging to
  dock it there: the preview shows only then. The Log is the exception: it
  docks at the bottom without Ctrl, since that is its place.
- **Put every panel back:** choose **Tools > Dock Floating Panels**. Dragging
  a window back onto the Viewer is unreliable on Linux, so use this menu
  item instead.
- **Put the Log back under the 3-D view:** choose **View > Put Log Back**,
  whether the Log floats in a window of its own or is docked on a side. It
  goes back to its caption line at the bottom (with the tools in the Classic
  layout); the other panels stay where they are.
- **Fold a panel:** the triangle at the right of the title bar, beside the
  cross, folds the panel to its title and opens it again, to give the other
  panels room.
- **Close a panel:** the cross at the right of the title bar. Open it again
  from the **Properties** menu.

The 3-D view and a floating panel stay linked: picking atoms, choosing a
mode or an orbital, or stepping through a trajectory updates both.

## Cutting the structure open

The **Clipping plane** panel (Tools menu in the Builder) removes everything on
one side of a plane, so the inside of a cluster, a cell or an orbital surface
can be seen. Tick **Clip**, then choose the plane:

- **Plane normal to x**, **y** or **z**: the Cartesian axes.
- **Miller plane (h k l)**: a plane of the unit cell; only for a periodic
  structure.
- **Plane of three selected atoms**: select three atoms first.

The **Offset** slider moves the plane across the structure, in angstrom from
its middle (from the three atoms' centre for an atom plane). **Flip side**
keeps the other half. The plane cuts atoms, bonds, orbital and density
surfaces and the unit cell, and a saved picture shows the cut.

## Sphere and cylinder quality

New display styles choose smooth atom spheres and bond cylinders automatically:
quality 90 for up to 2,000 drawn atoms, 70 for up to 4,000, and 50 for larger
structures. Small structures can gain further detail when enlarged; large MD
boxes keep the lower default for responsive rotation. Equivalent atoms drawn
at cell boundaries follow the style's quality too.

In **Render > Custom Style...**, releasing **Sphere quality** or **Cylinder
quality** sets that style's quality explicitly. Your chosen value is kept,
including 50, and takes precedence over automatic quality. Changing another
style setting leaves automatic quality active. Previously saved quality values
are also kept. PNG export and printing use the same scene quality; automatic
detail can increase for a larger output image.

## Details of the selected atom

With one atom selected, the bottom-left corner of the 3-D view shows its element and number, its x y z in angstrom and its residue name if it has one; with two atoms selected it shows the distance between them.

## Transparent atoms

In the Display panel (and in **Render > Custom Style...**), the **Atom Opacity** slider (0 to 100 %,
default 100) makes the atom spheres of a style see-through, so atoms behind
them show. The setting belongs to the style: use **Update** on the selected
atoms to give only those atoms a style with another opacity. Bonds stay
opaque, and a saved picture shows the opacity. Transparent atoms are drawn
back to front; where bonded and non-bonded atoms overlap in the view the
order between those two groups is approximate.

## Making room in the docked layout

- Drag the divider between the 3-D view and the panel column to make the
  column wider.
- Drag the divider between two docked panels to give one of them more height.
- The Viewer remembers the layout for the next time it opens.

## Display settings

**Render > Display Settings...** opens the Display panel in the Builder's side
column. It gathers the rendering settings that are otherwise spread over the
Render menu and the right-click menus, and every change it makes is the same
change the old place makes.

**Style** holds Display style, Color scheme, Ball and Stick Scale, Cylinder
Radius, Sphere Quality and Cylinder Quality. The two quality sliders have an
**Automatic (by atom count)** check box: when it is ticked the detail follows the
number of atoms drawn; moving the slider unticks it and keeps your value.
**More... (Custom Style)** opens the full Custom Style dialog.

**Colors** has the background and foreground colors (the background is white
unless you have chosen another, and the foreground follows it), and the colors of
orbital and density surfaces: a positive and a negative lobe color, the four
presets (R/G, R/B, B/Y, L/D), Solid, Mesh, Contour or Cloud of dots, and an
opacity slider.
These surface settings are shared by orbitals, densities and cube files, and
are remembered the next time you start ECCE. The right-click menus of the
orbital and cube panels still work and change the same settings. Cell edges
sets the color of the unit cell edges.

**Cloud of dots** shows an orbital or a density as an electron cloud. Each dot is
a place where the electron could be found; dense dots mean high probability.
The two colors are the two signs of the orbital. The box beside it sets the
number of dots (20 000 unless you change it). The isovalue has no effect on
the cloud. A core orbital hides inside the ball of its atom: choose a thinner
display style, such as Wireframe, to see it. ELF, LOL, NCI and the
electrostatic potential are not probabilities and are still drawn as surfaces.
In a cube file only orbitals marked as such are squared; other values are taken
as a density.

**Labels** has the Atom Labels choice, bond, residue and summary text labels,
the axes, and the a/b/c labels on the unit cell.

**The box of a molecular dynamics run**: when the run made the box itself around
a structure without a unit cell, **Geometry Trace** draws it with the lines of
the unit cell. It is the box of the frame shown, so at constant pressure it
grows and shrinks as you step or play. To hide it, choose
**Tools > Periodic Builder** and untick **Show Lattice**, as for a unit cell.
The box is not part of the structure: atoms outside it stay there, and it is
not saved. A run of a structure with a unit cell shows that cell as before.
Results without a stored box show none.

**Atoms of a periodic run inside the box**: **Geometry Trace** draws every atom of a
molecular dynamics run in a unit cell inside that cell, a molecule whole by its
centre, so the box shows the density of the system. The stored frames are not
changed: they follow each atom through the box wall, as diffusion and MSD need.
To see those paths, press **Show unwrapped** on the Geometry Trace toolbar.

**Coordination polyhedra** draws, around each chosen centre atom, the
polyhedron spanned by its coordinating atoms: semi-transparent faces in the
centre's element color with thin edges, so octahedral and tetrahedral sites,
corner and edge sharing, and distortions can be seen at a glance. The atoms
keep their display style.

**Render > Style > Coordination Polyhedra** switches them on and off from the
menu; **Render > Style > Coordination Polyhedra Settings...** opens this
section.

- **Centres**: element symbols, `TM` for all transition metals, or
  `selection` for the atoms selected now (it follows the selection); they can
  be mixed, e.g. `Si Al` or `TM selection`. The default is `TM`.
- The coordinating atoms are the atoms bonded to the centre. A centre with no
  bonds uses a distance cut-off instead, and so does every centre in a
  periodic cell, where the atoms are taken from the neighbouring cells as
  well, so a polyhedron at the cell boundary is complete.
- **Cut-offs (Å)** sets the cut-off per centre element, e.g. `Ti=2.6 Sr=3.0`.
  An element without one uses 1.25 times the sum of its covalent radius and
  that of oxygen. An entry that cannot be read turns red and is not used;
  it stays in the field until you correct it.
- A centre with fewer than four coordinating atoms gets no polyhedron; four or
  more in one plane (square-planar ML4) are drawn as a single face. More than
  24 within the cut-off is not a coordination shell, and no polyhedron is
  drawn for that centre.
- With the unit cell shown, a centre on a face, edge or corner of the cell is
  drawn at the equivalent positions too, as the cell's boundary atoms are;
  after Replicate the polyhedra follow the replicated block.
- The polyhedra follow every change of the atoms: editing, geometry trace
  steps and normal mode animation. They cannot be selected, are not part
  of the structure that is saved or exported, and are left out of the
  calculation's thumbnail picture.

The settings are remembered the next time you start ECCE, and a change applies
at once to every open Builder and Viewer.

**Reset to defaults** returns the style, background and surface colors,
opacity, surface type, cell and polyhedra settings to their original values.

## SCF iterations and unconverged steps

For ORCA, Gaussian 16, NWChem, CP2K, Quantum ESPRESSO and ECCE-QM
optimisations the Geometry Trace and the Geometry Step Plots offer two more series: **SCF Iterations per
Step** and **SCF Converged per Step** (1 yes, 0 no). When the SCF of a step
did not converge, a large cross marks it on the curve, whatever series is
plotted, and the key above the plot reads "SCF not converged". A line under the
plot names the step too, for example "The SCF did not converge at steps 3 and
4: their energies are not reliable." Cross and line are absent when every step
converged.

What is counted depends on the code:

- **CP2K** with an outer SCF loop: the sum over all inner runs of the step.
- **NWChem**: every SCF iteration since the last gradient, so the trial
  structures of the line search are included. For Hartree-Fock the number can
  be one or two larger than the iterations printed in the output, because
  NWChem also reports steps it does not print. An SCF that fails ends an NWChem
  optimisation: that step has an iteration count but no energy, so the cross
  is on the SCF series only.
- **Gaussian 16**: the cycles printed with each SCF energy. An optimisation
  with frequencies has one more point, the SCF at the start of the frequencies.

## Relaxed scans

In the Relaxed Scan panel a dihedral angle that passes 180° is shown from
-180° to 180° in the order of the angle, in the plot, the table and the CSV
file. **X axis: Step** gives the order in which the points were calculated.

**New calculation from this point** copies the calculation with the structure
of the point and keeps its run type. Choose the run type you want in the
Calculation Editor before you launch it: **Vibration** to check a maximum (one
imaginary mode), a **Transition State** type to refine it.

## Cell and stress along the steps

When the cell changes from step to step (a variable-cell optimisation or an
NPT run), Geometry Step Plots also offers the cell lengths a, b, c (Å), the
angles alpha, beta, gamma (°) and the volume (Å³).

A Quantum ESPRESSO relaxation of the cell also has the stress of every step:
Geometry Step Plots offers its six components and the pressure from its trace,
in GPa, with tension positive as in the Stress Tensor panel. The start
structure is not a step, so its stress is not in the plot. CP2K and ECCE-PW
print the pressure of each step, not the tensor; choose the pressure series.

## The unit cell against a reference

**Properties > Geometry > Unit Cell** shows the final cell of any periodic
result: a, b, c, the angles, the volume and the density. Choose a reference to
see the differences, in the unit of the row and in per cent:

- **Step**: a step of this calculation, the first one unless you choose
  another; 0 is the input structure (not for an imported output, which is stored
  with its last structure only);
- **CIF file**: for example the measured structure;
- **Another calculation**: its final cell, from any of your projects;
- **Typed values**: a b c α β γ in Å and degrees; one length is enough for a
  cubic cell, three for a cell with right angles.

A primitive cell and a conventional cell of the same crystal look different:
silicon has 60° and 3.9 Å in the one, 90° and 5.4 Å in the other. ECCE sees
this from the number of atoms, turns the smaller cell into the setting of the
larger one and says so below the table. When the two cells have no common
setting, only the volume per formula unit and the density are compared. A
reference of another substance is not compared.

**Volume change of a battery material:** when the two cells differ only in how
much Li, Na, K, Mg, Ca, Zn or Al they hold, such as LiCoO₂ and CoO₂ or LiC₆ and
graphite, the table has one row, the volume per formula unit of the host. Its
last column is the volume change in per cent. Open the discharged material and
choose the charged one as the reference to see the change on discharge.

**Formula units in this cell** comes from the composition (4 for the usual cell
of NaCl). It is the smallest formula, so a molecular crystal can need another
number: benzene C₆H₆ counts as CH, 24 in a cell of 4 molecules. Type 4 to get
the volume and the energy per molecule. For typed values, also give the number
of formula units in the typed cell.

The energy per formula unit is in Hartree, the difference from another
calculation in your energy unit. The difference means something only when
both runs used the same program, method and settings.

Below the comparison is the stress of each step, when the output has it, with
the pressure in GPa and in kbar (1 GPa = 10 kbar).

## Energy unit

ECCE has one energy unit for its energy plots: kJ/mol until you choose
another. Choose kJ/mol, kcal/mol or Hartree in the Relaxed Scan, IRC Path,
Reaction Energies, Geometry Trace or Geometry Step Plots panel. All of them
that are open are drawn again in that unit, also in other windows, and ECCE
remembers it for the next time.

The scan, IRC and reaction panels always show energy differences. In the
step plots and the Geometry Trace, kJ/mol and kcal/mol show the energy
relative to step 1; Hartree shows the energy as the program wrote it. Total
energies in tables and in exported files stay in Hartree. An exported CSV
file names the unit in the heading of each energy column.

Some panels have a fixed unit, written on the axis or in the heading:
pulling and umbrella sampling, molecular dynamics energies and the
Thermochemistry panel use kJ/mol, and the conformer and docking tables use
kcal/mol.

The Geometry Trace has the same **Plot:** choice of series as the
Step Plots, with playback unchanged.
