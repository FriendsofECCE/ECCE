# Workflows

A workflow is a set of calculations in which each step starts from the
geometry of an earlier one. The Organizer draws the steps as boxes joined by
arrows, so a series such as a cheap xtb search followed by DFT refinements of
the best structures can be set up, launched and followed in one place.
Calculations outside a workflow are not affected.

A workflow can hold calculations of ECCE-QM, ORCA, Gaussian-16, NWChem,
MOPAC, xTB, CREST, Quantum ESPRESSO, CP2K and MLP (MACE), in any mixture.
A periodic structure keeps its cell through a geometry arrow, so a MACE
step can relax candidates and a Quantum ESPRESSO or CP2K step refine the
result. A step that has not run yet gives its input structure.

A GROMACS run and a LAMMPS calculation can be steps too. A GROMACS step is
a copy of an earlier GROMACS step: its topology and settings come with it, and
it starts from the last structure of that run (equilibration, then
production). An xTB, ORCA or ECCE-QM step takes the last structure of a
GROMACS step, for a single point or a cut-out. A GROMACS step cannot start
from another code's structure, because that gives no topology; ECCE says so
and makes nothing. To start from your own files, use File > New > GROMACS
Calculation from Files and copy that run into the workflow.

**Cluster for a quantum step.** A step that follows a GROMACS or a LAMMPS step can take
a cluster instead of the whole box: the whole molecules that have an atom
within a radius (in &Aring;) of one atom of the run, for example a solute or one
water with its first shell. Molecules are never cut, and one that the box
wraps is put together again. In the New step window choose
&ldquo;Cluster round atom&rdquo;, give the atom and the radius, and the window
says how many atoms and molecules that is once the GROMACS step has run; for the
whole last frame it warns when the structure is large for a quantum
calculation (over about 300 atoms), but never stops you. Pointing at the step
in the workflow view shows &ldquo;cluster round atom 1, 4 &Aring;&rdquo;. The step is made with the atom number and the
radius; until the GROMACS step is Complete the step waits for its last frame.
The box of the run is needed, so a run without one gives a message and no
structure.

After a LAMMPS step the last frame is that of its stored trajectory, with the
box of that frame, and the same choice is offered for a quantum step. A
following LAMMPS step takes the whole last frame; no cluster is offered for it,
since a LAMMPS run needs its box.

**What travels between two GROMACS steps.** The next step starts from the
last frame, a .gro file, and that file holds the velocities as well as the
positions. A short re-equilibration is therefore not needed: the production
goes on at the temperature the equilibration reached. What does not travel is
the state of the thermostat and barostat (the .cpt file), so these start
afresh with the first steps; with the usual coupling times that is a few
picoseconds at most. The same holds for a step you made before the first
run had finished. A run made from a ready .tpr file has no .gro to replace: a
step that is to continue it does not become Ready, and its box says why.

**Deleting a step** deletes that step only. The steps after it stay and lose
their link to it.

## Making a workflow

1. Select a project in the tree.
2. Choose **File > New > Workflow...** (or **New > Workflow...** in the
   right-click menu of the project).
3. The workflow appears in the project. Selecting it shows the workflow view
   above and the table of its calculations below.

## Making a workflow from a calculation

A calculation you have already set up or run can become the first step of a
workflow.

1. Right-click the calculation in the tree and choose **Workflow > Make Workflow...**.
2. Give the workflow a name (the default is the calculation's name followed
   by `_workflow`) and choose **OK**.

The workflow is created in the calculation's folder and the calculation is
**moved** into it, not copied: its state, inputs, results and job record go
with it, and the original place is empty. The workflow view opens with the
calculation's box selected. A finished calculation's results are carried over
to the next step as for any finished step, so add the next steps from its box
or with **Apply Recipe**.

**Workflow > Move into** *name* in the same menu lists the workflows already in the
folder and moves the calculation into the chosen one as an unlinked step.

Both items are greyed out, with the reason as their tip, for a calculation
that is already in a workflow or that belongs to an MD study, and for one
whose job is submitted or running: its results are written back to where the
calculation is, so wait until the job has ended or terminate it.

From a terminal, with ECCE running:

    ecce-workflow make <calculation> [name]
    ecce-workflow move <calculation> <workflow>

## Making a workflow from several calculations

Calculations run one after another (an optimisation, a scan started from its
structure, a product optimisation started from the end of the scan) can be
gathered into one workflow afterwards.

1. Open their folder and select the calculations in the project table (Ctrl-
   or Shift-click). They must all be in that one folder.
2. Right-click one of them and choose **Workflow > Make Workflow from Selected...**, or
   **Workflow > Move Selected into** and a workflow of the folder.
3. The dialog shows the links ECCE proposes between the calculations, for
   example `scan → product (geometry)`. Untick any that is wrong, give a new
   workflow its name and choose **Move**.

All the selected calculations are moved into the workflow in one go, as for
**Make Workflow...**: nothing is copied or run again, and each box shows the
calculation's own state and results. The links are drawn as for steps made in
the workflow.

A link is proposed into a calculation from:

- the calculation whose orbitals or Hessian it started from, when it was made
  with **Duplicate with Final Orbitals** or took a Hessian
  from another step;
- otherwise, a calculation whose final structure is its starting structure:
  the same atoms in the same order, every interatomic distance within
  0.01 Å, in any orientation. A calculation that changed the structure (an
  optimisation, a scan) is preferred to a single point that ended where it
  started.

Each calculation gets at most one proposed link, always of the kind
`geometry`, and none that would close a loop. **Duplicate** and **Continue from
Last Geometry** record nothing about their source; the second is still found
by its structure. Moving into an existing workflow also proposes links from
the workflow's own steps.

From a terminal, with ECCE running:

    ecce-workflow create <new-name or workflow> <calculation>... [--auto-links] [--link A:B[=role]]...

`--auto-links` makes the links the dialog would propose; `--link A:B` makes a
link from calculation A to calculation B (names), with the role `geometry`
unless `=reactant`, `=product` or `=tsguess` is given. A link given with
`--link` replaces the proposed one into the same calculation.

## The view

Each step is a box with the code in its colour, the state of the calculation
(the icon and the name of the state, the same icon as in the Organizer tree;
see [Run states](run-states.md)) and the name
of the step. The first step is at the left; the steps that start from a step
are to its right, joined by an arrow labelled **geometry**; the label names what the
arrow carries, for example **geometry (maximum)** from a scan (see
Starting from a point of a scan, below).
Several arrows
from one box are branches.

Under the name, a small grey line gives the result of the step. A finished
optimisation or frequency step shows its total energy in hartree and, when it
has frequencies, how many are imaginary (below -1 cm⁻¹); a finished CREST step
shows how many conformers, protonation sites, tautomers or clusters it found,
and the energy window of a conformer search. While a step runs the line is the
first line of its Progress box, for example **MTD 9 of 14**; a step that
stopped shows the reason given in its Progress box. The line is empty until
there is something to say.

Click a box to select it; the calculation is selected in the tree and the
table at the same time. Double-click a box to open the calculation in the
tree. The right-click menu of a box is that of the calculation.

The code buttons are at the right of the view. The text under the drawing
says what to do next.

Selecting the folder the workflow is in, in the tree, closes the workflow view
and shows that folder's calculation table. Selecting the workflow opens the
view again.

Clicking a box selects that step; Ctrl+click adds or removes a box and
Shift+click selects the boxes from the last one clicked. The table below the
view selects the same steps, and Tools such as the Energy Calculator act on
them.

## Viewing a read-only workflow

A workflow in a read-only folder opens with its stored steps and links.
Viewing it leaves the stored workflow data unchanged. To change or run the
workflow, use a writable copy.

## Canvas height and orientation

Drag the divider between the workflow view and the calculation table to change
the canvas height; the Organizer remembers the position.
Use **Change tree orientation** above the canvas to switch between left-to-right
and top-to-bottom flow; this choice is remembered separately from the Study view.

## Adding the first step

1. Click a code button, for example **xtb**.
2. Fill in the name and choose **Create**. The step has no earlier step, so
   nothing is carried over.
3. The new step is selected. Double-click its box (or its row) to open the
   Calculation Editor of the code, and set the structure in the Builder as
   for any calculation.

## Adding a step from another (branches)

1. Click the box the new step starts from.
2. Click the code button of the code the new step uses.
3. In the **New step** window (it opens however the step is made: from a
   code button of the view or from **New** in the tree):
   - **Name:** is the name of the calculation. It may contain letters,
     digits, `.`, `_` and `-`, and must differ from the names of the other
     steps.
   - **Starts from:** shows the code, name and state of the selected step.
   - A first step, which has no source, has no carry-over choices: the
     window says it starts from its own structure.
   - **Final geometry** gives the new step the last geometry of the
     selected step. If that step has no result yet, its input geometry is
     used and the window says so.
   - **Charge and multiplicity** carries the charge and the spin
     multiplicity.
   - **Method (functional, basis set, dispersion, solvent)** gives the new
     step the level of theory of the selected step, when both are of the same
     code; the window names it, for example "B3LYP, 6-31G\*, dispersion
     GD3BJ, solvent Water". A basis set chosen per atom is kept while the
     atoms are the same. Settings that belong to one run (excited states,
     EPR, starting orbitals) stay behind, and so do the charge options when
     the step searches for a transition state. Untick it to set up the step
     from the beginning. For a step of another code the window says which
     method was not taken over; choose it in the Calculation Editor.
   - **Start from the source's Hessian** (ORCA after ORCA, when the
     source has a stored Hessian; on by default then) copies the Hessian
     of the source step into the new step. If the new step is a geometry
     optimisation, its input reads that Hessian as the initial Hessian
     (**Initial Hessian** in the Details of the run type, unless you set
     it to something else). A Hessian from the gas phase is a good start
     for an optimisation in water.
   - **Orbitals as the starting guess** is not available yet.
4. Choose **Create**. The new calculation is made inside the workflow and
   linked to the selected step, with these values filled in. No Calculation
   Editor opens by itself: double-click the new step to set it up. A CREST
   step made after an xTB optimisation needs no editing; it is set up when
   the xTB step has run.

Doing this several times from one box makes several steps that start from
the same geometry. A step can be set up before the step it starts from has
finished, using the input geometry of that step; set it up again, or
replace the geometry in the Builder, once the earlier step is Complete.

## Starting from a point of a scan

When the selected step is a relaxed scan, or an IRC, with a structure for
every point, the **New step** window has a **Structure of the scan** choice
instead of the final geometry:

- **Last point** is the end of the scan.
- **Maximum (highest energy)** is the point with the highest energy, the
  usual guess for a transition state.
- **Point number** is the point with that number in the scan's plot.

The new step starts from the structure of that point, and the arrow says
which: **geometry (last point)**, **geometry (maximum)** or **geometry
(point 5)**. If the scan has no such point, no step is made and the message
says so. Other steps are not offered the choice and carry their final
geometry.

## Starting from the best conformers of a CREST search

When the selected step is a CREST conformer search with a result, the
**New step** window also has **From the best conformers**, with a number
(3 to begin with, at most the number of conformers found). Ticking it makes
that many steps at once, side by side, each starting from one conformer: the
first from the conformer with the lowest relative energy, the second from the
next one, and so on. The arrows say which: **geometry (conformer 2)**. Each
step's Annotation gives the conformer's number and its relative energy.

For a cluster around an ion (for example Na+ with water) the window also has
**One per coordination pattern**. It makes one step for each pattern of
first-shell donor atoms found in the ensemble ("6 O", "5 O", "4 O" around
Na+), each starting from the lowest-energy conformer with that pattern, and
the Annotation names the pattern and how many conformers have it. The option
is not offered when the ensemble has no ion.

The relative energies belong to the CREST method alone, so they rank the
conformers of that search and are not energies to compare with a later
calculation. **Launch Ready Steps** launches all the steps at once.

## Joining steps

A transition-state search needs several structures: a reactant, a product
and, optionally, a guess for the transition state. A **join** is a step that
takes them from several steps at once.

1. Click the first box, then **Ctrl-click** the other boxes (two or three
   in all). Ctrl-click on a picked box takes it out again; a click without
   Ctrl leaves only that box.
2. Click a code button: **ECCE-QM**, **G16** or **ORCA**. Other codes cannot be
   joined.
3. In the **New join** window give the step a name and check the role of
   each source: **reactant**, **product** or **TS guess**. There must be
   one reactant and one product, and at most one TS guess. A source that is
   a scan has a choice of point as above. The window shows the search that
   will be made:
   - G16 with two sources: **QST2**. With three: **QST3**.
   - ORCA: **NEB-TS**, with the TS guess optional.
   - ECCE-QM: **TS from two ends**, with the TS guess optional; see
     [Transition state from reactant and product](ecce-qm.md#transition-state-from-reactant-and-product).
4. Choose **Create**. The step is made with the code's run
   type for this search, which also computes the frequencies, its own structure is the
   reactant's, and its charge and multiplicity are the reactant's. One arrow
   from each source goes to it, labelled with the role and the point, for
   example **TS guess (maximum)**.

Double-click the join to open its Calculation Editor. Its **TS Search** box shows the
structures taken from the sources; they are matched atom by atom and renumbered
as for any other TS Search,
so sources that list their atoms in different orders are handled there.

The atoms of the product are matched to those of the reactant so that the
fewest bonds are broken and formed. When both structures list the elements in
the same order, that numbering is kept unless another one changes fewer bonds.
A ring or a methyl group that you turned therefore stays turned. If the lists
differ, the handedness of the centres and then the shortest distances decide
between equal matches. Deuterium and tritium are never matched to hydrogen.

A warning under the structures appears in these cases:

- The atoms were renumbered because this changes fewer bonds. The warning lists
  the bonds that your own numbering would break and form.
- Your numbering was kept although with other numbers no bond would change. This
  is a reaction between equal places: the double proton transfer in the formic
  acid dimer, the 1,5-hydrogen shift in 1,3-pentadiene, the Cope rearrangement
  of 1,5-hexadiene, or F<sup>−</sup> + CH<sub>3</sub>F. Reactant and product are the same molecule,
  and only the numbers tell which atoms moved. Your numbering is kept when it
  breaks and forms at most six bonds in total. With more, the product is taken to
  be numbered in another way, and it is renumbered.
- No bond changes with the numbers that ECCE found. This is right for a change of
  shape, such as a rotation about a bond. For a reaction between equal places,
  list the atoms of both structures in the same order and tick **Keep my numbering**.
- Your numbering was kept, but another one changes as many bonds and moves the
  atoms much less. The warning names the atoms.
- Two matches with different bonds are about equally good.
- The match is not certain, because there were too many possible matches to try
  them all.

Compare the numbering of these atoms in both structures before the launch.

To use your own order, tick **Keep my numbering** under the pickers in the
**TS Search** box. ECCE then only checks that the elements agree in this order,
and names the first atom that does not. The product and the guess are still
turned and moved onto the reactant. The box is off at first; it is saved with the
calculation, and a duplicate has it too.

The join takes over the method of its reactant (or of another source of the same
code); the window names it, and a tick box turns it off.

A join can start when its reactant and product are Complete. The guess for the
transition state only has to have a structure: it need not be run. **Launch
Ready Steps** then launches the join and not the guess, and says so. To run the
guess first all the same, choose **Launch this step** on its box.

## Example: an SN2 reaction

**Examples > Workflows > SN2 Cl- + CH3Br** is a workflow of Gaussian 16
calculations at B3LYP/6-31+G(d), charge -1, for Cl- + CH3Br giving CH3Cl +
Br-:

1. the reactant complex, Opt+Freq;
2. a relaxed scan of the C...Cl distance from the reactant's geometry;
3. the product complex, Opt+Freq, from the last point of the scan;
4. a join of the reactant, the product and the maximum of the scan as TS
   guess: QST3 + Freq, with one imaginary frequency;
5. an IRC from the result of the QST3.

Open the calculations from the boxes to see the energies, the scan plot and
the vibrational modes.

## Launch Ready Steps

**Launch Ready Steps** (the button beside the instructions below the diagram) launches every step
that has not been launched and whose source step is Complete, in one go. Each
step is launched with the launch settings it already stores, as in
[Launch Selected](launch-selected.md): the window lists the steps with the
machine, queue and cores, and a step without usable settings is listed in
grey with the reason and is not launched; choose **Open in Launcher** to
set it up.

Steps whose source is not Complete yet are named in the message under the
list and are not launched. Unless **Run the remaining steps automatically** is
ticked, nothing is launched when a job finishes: choose **Launch Ready Steps**
again when the steps before have completed.

A step you have added yourself but not yet saved in the Calculation Editor still
has the run type it was made with, usually Energy. The question before the launch
names such steps with their run type. If you want another run type, tick **Leave
these steps out**, or press **Cancel**; then open the step, choose the run type
and save it. If the run type is right, launch as usual. Auto-run does not ask: it
launches such steps too, and names them in its message.

### Run the remaining steps automatically

The checkbox **Run the remaining steps automatically** (under **Launch Ready
Steps**, and in the Apply Recipe panel) is stored with the workflow and is off
by default. Ticking it launches nothing, and neither does opening the
workflow: the run starts when you choose **Launch Ready Steps**. From then on,
each further step is launched as soon as the step it starts from is Complete,
with its stored launch settings and without a window. A step that fails stops
its branch: the steps after it keep waiting. A step is never launched twice,
and the Organizer shows a message when it launches steps for you. Clearing the
checkbox ends the run; so does the last step completing.

The launching is done by the Organizer. With no Organizer open, the chain
pauses. A step that completes while the Organizer is open again continues the
run; for steps that completed while it was closed, choose **Launch Ready
Steps**.

### The play button on a box

Each box has a small triangle at its lower right. It is green when the step
can be launched now, and grey otherwise; point at it to see why (waiting for a
source step, already run, or excluded). Click the green one to launch just that
step, with the settings it already stores.
