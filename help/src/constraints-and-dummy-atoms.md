# Constraints and dummy atoms

A geometry optimisation moves every atom until the energy is lowest. Two
tools let you take control of it:

- a **constraint** holds a bond length, an angle or a torsion (a dihedral
  angle) at a value you choose, or holds atoms where they are, while the
  rest of the molecule relaxes;
- a **dummy atom** is a point in space, shown as `X`, with no electrons and
  no basis functions. It gives an angle or a distance something to refer to
  where there is no atom, such as the lone pair of ammonia.

This page uses both to draw the potential energy of ammonia as the
molecule is pushed from pyramidal towards flat.

## Where the constraints live

Constraints belong to the structure, not to a run type. You define them in
the Builder at any time, and ECCE keeps them with the calculation when you
save it. A calculation uses them only when its run type does (Geometry and,
for most programs, GeoVib); for any other run type they are kept and left out of the input.

The Calculation Editor tells you which case you are in. Its
notes line shows, for example:

> 2 constraints defined: used only by geometry optimisations

**Verify** repeats the note, and the input does not contain the constraints.
Change the run type to Geometry later and they apply, without being set
again.

## Define a constraint

1. In the Builder, choose **Tools > Geometry Constraints**. A panel opens in
   the side column; the same menu item hides it. You can also
   right-click in the 3D view while atoms are selected and choose
   **Constrain Selected Atoms...**.
2. Select atoms in the 3D view. Click the first, then add the others with
   **Shift+click** or **Ctrl+click**. Shift+click or Ctrl+click on a selected
   atom takes it out again.
3. The text at the bottom of the panel says what the selection would make, for example
   `Angle H2-N1-X5 (centre N1)`. Press **Constrain**.

Two atoms make a bond length, three an angle and four a torsion.
**Constrain** holds the value the geometry has now. **Restrain** pulls
towards it with a spring instead of holding it exactly. **Fix Atoms** holds
the selected atoms where they are; any number of atoms will do.

The panel can stay open while you edit the structure. If you delete an atom,
the constraints on it are removed and the panel says so; **Undo** brings the
atom and its constraints back. The other constraints stay on their atoms when
the atom numbers change.

The constraints made are listed in the dialog. Double-click one, or select it
and press **Edit Value...**, to change the number it holds. **Remove** drops
the selected rows and **Clear All** drops everything.

### Pick the atoms in any order

For an angle the **centre atom** is the one bonded to both of the others;
for a torsion the four atoms follow a chain of bonds. If you pick them in
another order, ECCE puts them right when only one order fits, and shows
what it made: `Angle H2-N1-X5 (centre N1)`.

If the atoms are not bonded the way the constraint needs (an angle between
three atoms where the middle one is not bonded to both, or any atom pair that
is not bonded), ECCE says so and asks before adding the constraint in the
order you picked.

### What each program can hold

The panel and the Calculation Editor say what the program of the calculation
cannot do.

- **ECCE-QM**: distances, angles, dihedrals and fixed atoms, also together, in
  Geometry. GeoVib does not use them, because frequencies need a
  minimum without constraints. An angle that is to be brought to 180° from a
  bent start stops the run.
- **ORCA**: distances, angles, dihedrals and fixed atoms, also together, in
  Geometry and GeoVib. With **Use symmetry** ticked it stops when a held value
  breaks the symmetry.
- **NWChem**: distances, angles and dihedrals, or fixed atoms, but not both, in
  Geometry and GeoVib. In a linear molecule it does not hold a distance; the
  message made with the input says so.
- **Gaussian**: distances, angles, dihedrals and fixed atoms, also together, in
  Geometry and GeoVib. It stops when an angle is held at 180°.
- **LAMMPS**: fixed atoms, in Geometry and Molecular Dynamics.
- **GAMESS-UK**: distances, angles and dihedrals.
- xTB, CREST, MOPAC, CP2K, Quantum ESPRESSO, the machine-learned potentials,
  GROMACS, ECCE-MD and ECCE-PW: ECCE writes no constraints for them.

### Was the value held?

When a Geometry or GeoVib run has ended, ECCE compares the final structure with
the constraints. If a value was not held, a warning stands at the top of the
**Progress** box of the calculation, with a line for each value, and the
Organizer's message area says the same when you select the calculation:

```
Geometry Constraints not held:
C1-C11 was to be held at 2.200 Å; the final structure has 1.536 Å
```

No warning means that every value was held: distances to within 0.01 Å, angles and
dihedrals to within 0.5°, and fixed atoms to within 0.01 Å of their places
in relation to each other. ECCE does not compare a scan, a restraint, a
constraint on a dummy atom that the program leaves out of its results, or a run
that ended early or did not converge.

The energy and structure of such a run belong to a molecule without that
constraint. Run it again; do not use the numbers as those of the held geometry.

Gaussian input written by ECCE 9.7.1 and earlier did not hold distances, angles and
dihedrals. To find such results, select the old calculations in the Organizer
and choose **Run Mgmt > Re-Parse Outputs**: the warning then appears where a
value was not held. In a terminal, `ecce-check-props <folder>` lists the
warnings of all calculations in a folder on this computer.

## Scan a coordinate (ECCE-QM, ORCA, Gaussian 16)

**Scan...** in the dialog steps a bond length, an angle or a torsion in
equal steps and relaxes the rest of the molecule at each step. It is
available for ECCE-QM, ORCA and Gaussian 16 calculations.

1. Select the atoms in the 3D view, as for any constraint.
2. Press **Scan...** and enter **Steps:** and the step size.
3. Save the calculation, and run it as usual.
4. In the Viewer, choose **Properties > Relaxed Scan**. The panel plots the
   energy against the scanned coordinate and lists the points. Under
   **Options ▸**, choose the **Energy unit:** (kJ/mol, kcal/mol or Hartree) and
   click **Export...** to save the table.

The panel shows the plot or the table (**Show**), **New calculation from this
point** and the playback row. The other controls (energy unit, **Zero**, **X axis**,
**Join**, **Small multiples**, **Fit Morse** and its **Window**, **Compare...**,
**Clear comparisons**, **Counterpoise single points** and **Export...**) are
under **Options ▸**. **X axis** chooses the scanned coordinate or the step
number; the table is always in step order. Its settings apply also while it is closed, and whether it
is open is remembered. The **IRC Path** panel has the same layout, with the
energy unit and **Export .csv...** under **Options ▸**.

For a diatomic molecule nothing else can relax, so the scan of its bond is
the plain (rigid) energy curve.

### Rigid scan: a scan on an Energy run

Choose the run type **Energy** instead of **Geometry** and the scan becomes a
**rigid scan**. The coordinate is set to each value in turn, the part of the
molecule beyond it moves along as one piece, and nothing else is relaxed: one
energy per structure. It is much faster than a relaxed scan. The Calculation
Editor says "Rigid scan", and the result is in **Properties > Rigid Scan**,
the same panel as the Relaxed Scan panel. A held coordinate is not used by a
rigid scan. ECCE-QM, ORCA and Gaussian 16 can do it; the other codes say so in the
Calculation Editor.

A rigid scan is the right choice for:

- a diatomic molecule, where nothing else can relax anyway;
- a van der Waals curve between two molecules, with each molecule kept as it is;
- the barrier of a torsion as a first look.

It overestimates barriers and the energy at short distances, because the
molecule cannot adjust: bond lengths and angles next to a torsion would
relax, and the neighbours of a squeezed bond would move away. Take the shape of
the curve from it, then use a relaxed scan for numbers.


### Orbitals at a scan point

For ECCE-QM, ORCA and Gaussian 16 scans with orbitals stored at every point, selecting a
row also selects that point's MOs, MO Diagram, Density Map and Density
Profile. Their note identifies the point. ORCA and Gaussian 16 input generated by ECCE
request the needed orbitals automatically. Calculations with only the
final orbitals keep the last computed point and identify it in the note.

### Which point the other panels describe

Charges, dipole moment, vibrations and other results of one structure are
stored for one point only. Each of these panels starts with a line naming
that point, for example **Point 5 of 5 (last point)**, and the point you have
selected if it is another one. **Energies** also gives the total energy of
the selected point. A hollow diamond on the curve marks the point these
results belong to.

The same holds for an **IRC Path**. There the results are those of the
transition state for ORCA, and of the end of the path computed last for
ECCE-QM and Gaussian 16. Vibrations and thermochemistry of an IRC job always
belong to the transition state.

### Compare scans

**Compare...** opens the same calculation browser as **File > Open**. Browse
projects on a configured data server or the local filesystem and choose a
calculation to add. Repeat to add more curves, including scans in other
folders. Only scans with energies and the same coordinate unit (distance
or degrees) are accepted. **Clear comparisons** returns to the active scan.
The key names each curve; identical names use their full calculation URLs.
Only points belonging to the active calculation select structures in the viewer.
The table and playback continue to show that calculation's original point order.

### Choose the energy zero

**Zero** applies to every drawn curve independently:

- **Lowest point** (default): subtract the lowest sampled energy.
- **Largest coordinate**: subtract the energy at the largest sampled coordinate,
  for an interaction curve referenced to its dissociation side. This is a finite
  sampled separation, not an extrapolation to infinity. For torsions it simply
  means the largest numerical angle.
- **First point**: subtract the first point in the scan's stored order.

Energies are shown in the selected kJ/mol or kcal/mol unit. No zero choice
changes the stored absolute energies.

### Join inward and outward scans

Tick **Join** to merge scans with matching first-point structures and energies,
then sort by coordinate. The atom order and elements must match; interatomic
distances must agree within 0.0001 Å, the first coordinate within 0.00001
(in its coordinate unit), and the first energy within 0.000001 hartree.
Translated or rotated copies match. Scans without first-point structures,
or with different starts, remain separate; the status line reports how many
were merged. Check that the calculations describe the same electronic state,
method, basis and scanned atom selection before joining.

The shared first point is kept once; other overlaps are kept, so hysteresis
is not averaged away. **First point** still references the common start even
if sorting puts it in the middle. Untick **Join** to restore separate curves.

### Small multiples and combined exports

Tick **Small multiples** to stack one panel per resulting curve, each with its
own energy scale and a common coordinate range and bottom x axis. Joined
scans occupy one panel. Scroll the plots, or enlarge or float the panel, when
comparing many systems. The common x range stays fixed while zoom and pan
change each panel's y scale.

**Export...** offers CSV and PNG. Both include all compared curves with the
chosen zero and Join setting; PNG uses the current overlay or small-multiples
layout on white. CSV contains one labelled block per curve, with its source
calculation URLs, coordinate, absolute energy in hartree and relative energy
in the selected unit. Morse-fit samples are drawn in PNG only. The table
continues to describe the active scan.

### Counterpoise correction

For a completed ECCE-QM or ORCA relaxed scan, define at least two fragments
in the stored structure and save them (see
[Scripting](scripting-and-ai.md#fragments-and-orca-counterpoise-inputs)). On a completed
scan the save stores the fragment definitions only: the scan stays completed, with its
structure and results unchanged. **Counterpoise single points** creates
one new Energy calculation beside the scan and requests its launch with the
scan's machine settings. Check submission and progress in the Organizer.
The calculation runs the complex and each fragment, both in the complex basis
and its own basis, at every stored geometry, sequentially in one job and one
run folder. The scan's theory, basis, charge and fragment states are retained;
there is no further optimisation.

When all points complete, the scan table gains **ΔE (raw)** and **ΔE (CP)**
in kJ/mol or kcal/mol. ΔE (CP) is E(complex) minus the sum of fragment energies
in the complex basis (EINTCP); raw uses fragment energies in their own bases.
Both are interaction energies at each stored geometry. The original total
energy and relative-energy columns remain in the table. The plot shows raw
and CP interaction energies, and CSV and PNG exports include both curves.
CSV also retains the original scan total energy and an explicit CP energy
column in hartree.
Each ECCE-QM complex starts from the orbitals the scan stored at that point, so
that it stays in the scan's electronic state. A red warning under the plot names the points
where the energy of the complex still differs from the scan's by more than
0.1 kJ/mol, and the table marks them with **!**: such a point ended in another
electronic state, and its ΔE values must not be used. This can happen for a
stretched ion pair when the scan has no stored orbitals (an ORCA scan, or one with
**Store orbitals at every point** switched off).
The separated fragments at each geometry define zero for these curves;
**Zero**, **Join** and **Fit Morse** do not alter them. Other compared scans
retain their own relative-energy references. Compare methods, fragment states
and references before interpreting an overlay.

The source scan is linked to its new calculation, so reopening the scan shows
the completed correction. Incomplete or failed jobs and mismatched geometry
counts do not produce a partial CP column. A repeated action names the existing
calculation rather than submitting it again. Gaussian 16 scans and CP-corrected
optimisation are not supported by this action.

### Fit a Morse potential to a bond scan

Tick **Fit Morse** in the Relaxed Scan panel of a bond-length scan to fit

V(r) = Dₑ (1 − e^−a(r − rₑ))² + E∞ − Dₑ

to the scan points by least squares. **Window:** is the energy above the
lowest point up to which points are used, in the energy unit of the panel;
left empty, every point below the energy at the longest distance (the bound
part of the curve) is used. The label after the field shows the unit, which
follows **Energy unit:**; changing that unit, here or in another panel, converts the
number in the field. Press Enter in the field to fit again. Unticking **Fit
Morse** hides the curve and the box. The fitted
curve is drawn dashed, and the box under the plot lists (select and copy the
text):

- **Dₑ**, the depth of the well, in eV and kJ/mol, and the range parameter
  **a** in Å⁻¹;
- **rₑ**, the bond length at the minimum, in Å;
- **ωₑ**, the harmonic wavenumber in cm⁻¹, from the force constant
  k = 2Dₑa² and the reduced mass of the two scanned atoms (most abundant
  isotopes);
- **ωₑxₑ** = ωₑ²/(4Dₑ), the anharmonicity of the Morse potential, in cm⁻¹;
- **D₀** = Dₑ − ωₑ/2 + ωₑxₑ/4, the dissociation energy from the lowest
  vibrational level;
- the RMS residual of the fit, which shows how well a Morse curve describes
  the points.

The fit is that of the command `ecce-morse <calculation folder> [--window
kJ/mol] [--atoms I,J] [--masses M1,M2] [--json]`, which gives the same
numbers outside the Viewer. It needs a calculation stored on this computer,
and the scanned bond: ECCE takes it from the scan in the input, or, for a
diatomic, the two atoms; otherwise name it with `--atoms`. Where the
curve does not level off by the longest distance (a restricted Hartree-Fock
dissociation curve, for example), Dₑ and D₀ describe the fitted function, not
a dissociation, and the residual is large.

### Play the points of a scan or an IRC

The **Relaxed Scan** panel and the **IRC Path** panel have a playback control
under the plot. Its buttons step through the points and show each structure
in the 3D view. **Delay:** sets the time between points in milliseconds
(50 on the IRC Path and 500 on the Relaxed Scan by default), as in the
Geometry Trace. **Repeat:** says what **Play** does at the last point:
**off** stops there, **from the start** starts again at the first point, and
**back and forth** (the default on these two panels) plays backward to the
first point and on until you press stop. The IRC Path panel gives the energy in the unit chosen under **Energy
unit:** and the reaction coordinate in amu½·bohr.

## Reaction path settings (Gaussian 16)

For the **IRC** run type, **Runtype Details...** has a **Reaction Path** box:

- **Max points per direction:** the number of points followed on each side of
  the transition state (Gaussian's default is 10).
- **Step size:** the step between points, in units of 0.01 bohr*sqrt(amu)
  (Gaussian's default is 10, that is 0.1).
- **Direction:** **Both**, **Forward** or **Reverse**.

The input keeps the plain `IRC=(calcfc)` while all three are at their defaults.
The input geometry must already be the transition state.

## Use symmetry

The Calculation Editor's **Use symmetry** box lets the code keep and exploit
the point group of the starting structure. A transition-state search (TS,
QST2, QST3, NEB-TS, Two Ends), an IRC, and a calculation whose structure carries
constraints or a scan must be able to leave that point group, so the editor
unticks the box when you choose one of these run types or when the structure
gains constraints, and says so under Settings. Gaussian then gets `NoSymm`;
the other codes get their own no-symmetry setting. You can tick the box again;
that choice is kept until the run type or the constraints change.

## Dummy atoms

The element `X` is the dummy atom. In the Build panel, open **More...** for the
whole periodic table and choose `X`; hold the pointer over it for a reminder
of what it is. It takes part in the structure like any atom:

- it can be bonded to an open site, and then lies at a bond length from that
  atom;
- constraints can use it, and its number counts in the atom list;
- it is not in the formula, adds no electrons and gets no basis set;
- the bond to it is only for drawing and does not reach the input.

Not every code can use one. If the calculation's code cannot (Quantum
ESPRESSO, GROMACS and the NWChem molecular dynamics codes), choosing `X` in
the Builder says so and no atom is added.

### A dummy atom on a saturated centre

Attaching `X` at an open site only works where the atom has one. The carbon
of methane has none, so place the dummy atom from the atoms around it instead:

1. In the Builder, select the atoms the position is to come from. The order
   you pick them in matters for the axis mode below.
2. Choose **Tools > Add Dummy Atom...**, or right-click in the 3D view and
   choose **Add Dummy Atom...**.
3. Choose where `X` goes:
   - **At the centre of the selected atoms**: at the centroid of the
     selection.
   - **On the axis through the atom picked first**: the line runs from the
     centroid of the other selected atoms through the first atom. `X` lies
     the distance you give (1.0 Å to begin with) from that atom,
     **beyond** it or **between** it and the others.
4. Press **OK**. `X` is added, not bonded to anything, and selected. **Undo**
   (Ctrl+Z) removes it again.

For methane, pick the carbon and then three hydrogens and choose the axis
mode, beyond: `X` lies on the C3 axis, 1.0 Å from the carbon, opposite the
three hydrogens. For ammonia, pick the three hydrogens and choose the centre.
The dialog starts in the axis mode when the first atom is bonded to all the
others, and in the centre mode otherwise.

## Example: the potential of ammonia

1. Make a new calculation with NWChem and open it in the Builder.
2. Choose **Mode > Atom** (Ctrl+5), element N, with the shape Tetrahedral.
   Click in the 3D view to place the nitrogen. It has four open sites.
3. Choose element H, and click three of the open sites.
4. Choose element `X` and click the fourth open site. The dummy atom lies on
   the axis of the molecule, opposite the three hydrogens.
5. Choose **Tools > Geometry Constraints**. Select `X`, then `N`, then one
   hydrogen, and press **Constrain**. Do the same for the other two hydrogens.
   Each of the three X-N-H angles is now listed.
6. Double-click an angle and give it a value, for example 100. Give the other
   two the same value.
7. Save the structure. In the Calculation Editor choose the run type
   **Geometry**, choose a basis set and run the calculation.

The molecule relaxes with the three angles held. Change the three values (80,
90, 100, 110, 120) and run again: the energies against the angle draw the
potential, with a barrier where the molecule is flat.
