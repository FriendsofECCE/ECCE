# MD Analysis of a GROMACS run

The **MD Analysis** panel analyses the files a GROMACS run brought back: the
trajectory (`traj.xtc`), the topology (`ecce_pp.top`) and the energy file
(`ener.edr`). Open it from the
**Properties** list, in the Energies group beside **Speed Distribution** and
**Displacement (MSD)** (see [Speeds and diffusion](md-speeds-and-diffusion.md)).
ECCE computes the analyses itself, so GROMACS need not be installed on this
computer. Only these need it (`gmx`):

- the **charge** density profile, and the radial distribution and density
  profile of a box that is not periodic in all three directions;
- every analysis of a run stored without `ecce_pp.top`: its atoms are then
  listed only in `topol.tpr`.

Where GROMACS is missing, **Run** is grey for these and the line at the bottom
of the panel says why.

For runs of ECCE-MD and LAMMPS the panel offers the analyses ECCE makes itself,
without `gmx`: the radial distribution, the density profile, the chain size and the
energy terms, and for LAMMPS also the RMSD, the RMSF, the radius of gyration and
the hydrogen bonds. It reads the trajectory that ECCE fetched with the run
(`eccemd.gro` or `lammps.lammpstrj`; at most 500 MB); the energy terms come from
the table in the output (`eccemd.mdout`, `lammps.lmpout`). For LAMMPS the
hydrogens of a donor, and molecules made whole, come from the bonds in the run's data; the
RMSD, RMSF, radius of gyration and hydrogen bonds need real units (not a bead
model), and with **From** empty they leave out the equilibration.

## Using the panel

1. Choose the **Analysis**.
2. Choose the groups. The lists hold every molecule type, residue name,
   element and atom name of the run's topology. `protein` is the whole protein;
   a single chain is a molecule type, such as `molecule:Protein_chain_A`. A
   group may also be typed:
   `residue:SOL & element:O` is the oxygen atoms of the water (both conditions
   hold), `element:Na,K` is the sodium and potassium atoms, `all` is every atom.
3. Set the parameters of the analysis, and **From** and **to** (ps) to use
   part of the run only.
4. Press **Run**. The tool runs in the background; the line at the bottom of
   the panel shows that it is running, then how long it took and any notes.

The plot shows the result; the box below it gives the numbers (positions,
averages) and the GROMACS commands that were run, and can be copied.
**Export .csv...** writes the curves and the numbers.

## Analyses

- **Radial distribution g(r)**: computed by ECCE. g(r) of the **Selection** around
  the **Reference**, and the coordination number cn(r), the number of
  Selection atoms within r of one Reference atom (**Plot** switches between
  the two). The numbers give the first peak, the first minimum after it and
  cn(r) at that minimum: the number of neighbours in the first shell.
  Atoms of the same molecule are counted too, so bonded atoms give sharp peaks
  at short distances and add to cn(r); `gmx rdf` does the same by default.
  **Cut-off** is the largest r (empty: half the shortest box edge), **Bin
  width** the resolution, 0.002 nm unless set.
  With **From** empty, this analysis and the density profile leave out the
  equilibration of an ECCE-MD or LAMMPS run; 0 includes it.
  The energy terms of an ECCE-MD or LAMMPS run show the whole run, but their averages start
  at production: **From** then shows that start and the line of averages says it
  ("Averages from 20 ps"); 0 averages the whole run.
- **Energy terms**: temperature, pressure, density, the energies and every other
  term of the run's energy file (`ener.edr`). ECCE reads the file itself, so this
  works without GROMACS, for runs made earlier too. All terms are listed;
  tick those to plot against time. For each the numbers give the average, the
  error estimate, the RMSD and the total drift (the change of a straight line
  fitted to the term from start to end), defined as in `gmx energy`. If the run
  was stopped while it wrote the file, the part before that is shown and a line says so. Terms of
  different units share one axis, so plot those with similar values together.
  **Energy unit** shows the energies in kJ/mol, kcal/mol or Hartree, in the plot,
  the numbers and the exported table; it is the same setting as in the other
  energy plots. They are energies of the whole box, not per molecule. A bead
  model with reduced units keeps them, without a unit.
  Of a LAMMPS run the terms are those of its table: temperature, potential,
  kinetic and total energy, pressure, volume and density, in the same units as a
  GROMACS run (kJ/mol, K, bar, nm³, kg m⁻³); a run in reduced units gives its
  energies per atom, as LAMMPS prints them.
- **RMSD**: the mass-weighted root-mean-square deviation of the **Group** from
  a reference, after a least-squares fit on the same group. **Compared with**
  chooses the reference: the start of the run, a frame of the run (give its
  time in ps), the average structure (the mean of the frames fitted on the
  start), or the starting structure of another calculation with the same atoms
  (give its folder). The plot and the CSV name the reference. Another
  calculation can be compared with only for GROMACS runs. For a protein of
  several chains see [Several chains](#several-chains).
- **Chain size: Rg and end-to-end distance**: every molecule of the Group is
  a chain, for instance a polymer, a peptide or a lipid. For each frame the
  plot shows the mean over the chains of their radius of gyration and of the
  distance from the first atom of the chain in the Group to its last. See
  [Chain size](#chain-size) below.
- **RMSF per atom or residue**: how much each atom moves about its average
  position during the run (root-mean-square fluctuation). The RMSD above has
  one value per frame and tells whether the whole structure has drifted from
  the start; the RMSF has one value per atom and tells *where* the molecule is
  flexible. In a protein the helices and sheets stay low, and loops and chain
  ends stand out as peaks; a residue that becomes quieter when a ligand is
  bound is held by it. See [RMSF](#rmsf) below.
- **Radius of gyration**: the mass-weighted radius of gyration
  of the Group and its components about x, y and z. For a single molecule
  (a protein chain) it measures its size; for a group of separate molecules
  (ions, solvent) it is the spread of the whole group. For a protein of
  several chains see [Several chains](#several-chains).
- **Density profile**: computed by ECCE, the charge density by `gmx density`. The number density (nm⁻³), mass density
  (kg m⁻³) or charge density (e nm⁻³) of the Group in **Slices** along the
  **Axis**, averaged over the frames: layers at an interface or in a slab.
- **Hydrogen bonds**: the number of hydrogen bonds within the Group, or
  between it and the second group, in each frame; a table of which atoms are
  bonded and for how much of the time; and the lifetime of the bonds. Use it to
  see which hydrogen bonds hold a structure or a ligand in place, and how fast
  they are exchanged in a liquid. See [Hydrogen bonds](#hydrogen-bonds) below.

- **Membrane: area per lipid and thickness**: listed when the run holds a
  membrane of two leaflets across z. Needs no groups. **Leave out the first (ns)**
  is where the averages start (empty: a third of the run is left out); the
  curves show the whole run, and **Plot** switches between area and
  thickness. Cholesterol counts as a lipid. See
  [A membrane, step by step](gromacs-membrane.md).

## Several chains

ECCE makes every molecule whole, puts up to 64 molecules of the group next to
each other in the first frame, and follows each through the box from there. In a
pull or an umbrella window, the two pull groups are put at the distance GROMACS
holds them, so a chain that was pulled away is not folded back to the others.

`gmx gyrate` and `gmx rms` leave each chain where the trajectory has it, often on
another side of the box, and then give other numbers. They agree with ECCE after
`gmx trjconv -pbc cluster`, or `-pbc nojump` when a chain leaves the others.

## Chain size

Choose the **Group**: `all` for a melt of chains, `residue:PE` for the
polymer in a solvent, `atom:CA` for the backbone of a peptide (its end-to-end
distance is then from the first CA to the last). A molecule with a single atom in
the Group is left out, and a note says how many were.

The text gives the mean radius of gyration and the mean end-to-end distance with
their standard deviations over all chains and frames, and the ratio
⟨R<sub>ee</sub>²⟩/⟨R<sub>g</sub>²⟩: 6 for an ideal (random-walk) chain, 12 for a
straight rod. A chain is made whole along its bonds; ECCE-MD and LAMMPS runs
list no bonds here, so there each atom of the chain is taken next to the one
before it. The same program computes it for GROMACS, ECCE-MD and LAMMPS runs, in
the units of the run (σ for a bead model in reduced units).

## RMSF

Choose the **Group** and, under **Values**, *per atom* or *per residue*. The
plot has the atom number or the residue number of the run along x. The value
of a residue is the mass-weighted root mean square over its atoms in the
group: for a protein, choose `atom:CA` to see the backbone alone, or the whole
chain to include the side chains. **Export .csv...** names each atom or
residue beside its number.

**Colour atoms by RMSF** shows the result on the structure: pale yellow for no
fluctuation, over orange, to dark red for the largest value; atoms outside the
group are grey. Untick it to get the normal colours back. It needs the
structure in the viewer to be that of the run, with the same atoms.

How it is computed:

- Each frame is first moved and turned to fit the starting structure
  (mass-weighted least squares on the same group), as for the RMSD, so that
  the tumbling of the molecule does not count. The fluctuation is then taken
  about the average of the fitted frames. For one molecule the numbers are
  those of `gmx rmsf`.
- Periodic box: molecules cut by the box edge are made whole along their bonds
  before the fit. A molecule that is put back on the other side of the box
  between two frames is followed across the edge, so in a group of several
  molecules (a dimer, a protein with its ligand) a jump is not counted as
  motion. `gmx rmsf` does not do this and gives larger numbers there.
- A group of several molecules is fitted as one body. For a liquid the
  molecules diffuse apart: the RMSF then grows with the length of the run and
  says nothing about flexibility. Use
  [Displacement (MSD)](md-speeds-and-diffusion.md) for diffusion.
- The first part of a run, while the structure still relaxes, adds to the
  RMSF. Look at the RMSD first and start **From** where it has levelled off.
- When residue numbers repeat (several chains each starting at 1), the axis
  counts the residues of the run instead.

The fit needs at least three atoms.

## Hydrogen bonds

Choose the **Group**, and a **Second group** for the bonds between two groups (a
ligand and its protein, a solute and the water); leave it empty for the bonds
within one. A bond between two groups counts whichever of them has the
hydrogen. The hydrogens need not be in the selection: `element:O` is enough
for water.

A hydrogen bond is present in a frame when the donor and the acceptor are at
most **Distance** apart (0.35 nm unless set) and the angle between the
donor-hydrogen and the donor-acceptor directions is at most **Angle** (30°
unless set; 0 is a straight bond). Donors are N and O with a hydrogen bonded to
them, acceptors N and O. The nearest periodic image is used, in rectangular and
triclinic boxes. With these limits it is the definition of `gmx hbond` in
GROMACS 2024 and later.

**The table** has one row for each donor, hydrogen and acceptor, the most
frequent first:

- *occupancy*: the share of the frames in which the bond is present. In a
  protein a bond near 100 % is part of the structure, one of 10 % is a chance
  contact.
- *mean distance* (donor to acceptor) and *mean angle*, over the frames in which
  the bond is present.

In a liquid nearly every pair of neighbours is bonded at some time, so there are
very many pairs, each with a low occupancy. The table shows the first 100, and
the notes at the bottom of the panel say how
many there are.

**The lifetime** tells how long a bond lasts. **Plot** switches to the
correlation C(t) it is taken from: of the bonds present at one time, the share
that is present a time t later, averaged over all starting times. The lifetime
is the time at which C(t) has fallen to 1/e (37 %).

- This is the *intermittent* definition: a bond that was broken in between and
  has formed again counts as present. A bond that swings past the limit for a
  moment is therefore not counted as ended, and the result depends little on
  how often frames were saved. The *continuous* definition, which ends a bond
  the first time it is seen broken, gives shorter lifetimes; do not compare the
  two.
- *Lifetime shorter than*: C(t) is below 1/e already one frame later. Save
  frames more often (in water at room temperature, every 0.1 to 0.5 ps) to
  resolve it.
- *Lifetime longer than*: C(t) stays above 1/e up to half the length of the run,
  the longest time compared. The bonds are kept, or form again between the same
  atoms. For a protein this is the usual result; the occupancies then say more.
- It is an average over all bonds of the choice. For one bond, choose groups
  that contain only its atoms.

**Export .csv...** writes the number of bonds, C(t) and the table side by side in
one file. For a large liquid and a long run the trajectory is read several times
and C(t) is taken over a part of the hydrogens, which the notes at the bottom
then say, so that the memory needed stays limited (about 300 MB).

## Residence time in a shell

Choose **Residence time in a shell**, the centre as Reference (for example
`atom:NA`) and one atom of each solvent molecule as Selection (the water
oxygen, `atom:OW`). **Shell radius** is the cut-off; empty, the first minimum
of g(r) is used. **t\*** is how long a molecule may be away from the shell
without the stay being counted as ended (2 ps is the usual choice); 0 counts
every absence as the end. The plot is C(t), the share of the molecules that
were in the shell at one moment and are still there a time t later; the mean
residence time comes from an exponential fitted to it where C(t) is at least
0.135, and the text area gives the fit range, the number of molecules that
visited the shell and the mean number in it. It says so when the frames are
too far apart for the time found (under three frames) or the run is too short
for it (the time is more than a third of the run).

For a student: the residence time says how long a water molecule stays next to
the ion before it is replaced by another, so a long time means a tightly held
shell and a short one a loosely held shell. It is not the time a molecule is
inside the cut-off at all: a molecule that steps out and back at once counts
as staying only if t\* allows it, so compare times only when t\* and the
cut-off are the same.

## Ionic conductivity

Choose **Ionic conductivity**, the cations as Cations (for example `atom:NA`)
and the anions as Anions (`atom:CL`), and the **Temperature** of the run in K.
An ion of several atoms (nitrate, ammonium) is all its chosen atoms of one
molecule, followed by their centre of mass. The charge of an ion is taken from
the run: the sum over its atoms in the topology (GROMACS) or in the data file
(LAMMPS, atom styles full and charge), and the text area says which
charges were used (for example "NA +1, CL -1, from the topology"). A force
field with scaled charges (0.75 to 0.85) gives the formal, rounded charge,
and the text says so. If the run does not give charges (ECCE-MD, or a LAMMPS
data file without charges), the
text says they were assumed, +1 and -1; type the right ones in **Charge of
cations** and **anions** (a typed charge always wins), for example +2 and -1
for calcium chloride. The plot is the mean-square displacement
of the cations, of the anions and of the total charge; the text area gives two
conductivities in S/m, each with an error from five blocks of the run, the
transference numbers, the diffusion coefficients and the fit range (a straight
line over the last three quarters of the lags).

The first number (Nernst-Einstein) takes the diffusion of each kind of ion
alone and adds up their share, as if the ions moved independently. The second
(collective) follows the displacement of the total charge, so it also counts
how the ions move together: an ion pair that moves as a pair carries no
current, and the collective number is then the smaller. It is noisier,
because the whole box gives one number where the first has one per ion; it
needs a long run, and the error says how much. If the two differ by more than
their errors, trust the collective one only when the run is long enough for
its error to be small. The transference number of an ion is its share of the
Nernst-Einstein conductivity.

The program warns, in the text area, when the run is too short for the
straight line (the ions have not moved farther than a neighbour, or the
displacement does not grow in proportion to time), when there are under 10 ions
of a kind, and when the frames are so far apart that ions move about half the
box between two of them, which makes both numbers too small.

## Elastic constants

For a LAMMPS run that was set up with **Elastic constants of the crystal**. Choose
**Elastic constants** and press Run; there is nothing else to choose. It gives the
6 x 6 matrix in GPa, the bulk, shear and Young's modulus (Voigt, Reuss and their mean, Hill)
and the smallest eigenvalue: a crystal is stable if that is positive. Runs at a
temperature have an error beside each constant. A line of its own says when the cell was
not at rest before it was strained.

## Viscosity

Choose **Viscosity** and press Run; there are no atoms to choose. It gives the
shear viscosity of a liquid at rest in mPa s (water at 25 °C has 0.89). In a
liquid the stress on the box fluctuates all the time. The longer such a stress
lasts, the more viscous the liquid is. The program follows how fast the
pressure tensor forgets its value and adds this up over time (Green-Kubo).

The plot is that sum, the running integral. It rises, becomes level, and later
wanders, which is only noise. The viscosity is the height of the level part,
the plateau, marked by two lines. The program chooses it; type two times in
**Plateau, from and to** (for example `5,10`) to choose it yourself. The text
area gives the value, its error from five blocks of the run, and the same
viscosity calculated another way (Einstein) as a check.

What the run needs:

- **Pressures every few fs**: set the interval of the energies to a few steps.
  At the usual interval of 1 ps the result is worthless, and the text says so.
- **Constant volume** (NVT or NVE), at the density a run at constant pressure
  gave. A thermostat that gives the atoms random kicks (Langevin) changes the
  viscosity.
- **Length**: at least some hundred times the plateau time. A thin liquid such
  as water needs 1 ns or more, a viscous one much more. Four times the length
  halves the error.

It works for GROMACS and LAMMPS runs. LAMMPS runs set up with an older version
did not write the pressure tensor and must be run again. ECCE-MD does not write
it. For a bead model the value is in reduced units.

**Add to plot** (g(r) only) runs the analysis again and keeps the curves
already drawn, each named by its two selections, for example Na-O, Cl-O and
Na-Cl in one plot; **Export .csv** then has all of them.

**Thermal conductivity** is for LAMMPS runs that were set up for it. It is
read as the viscosity is, with the heat flux in place of the pressure, or from
the slope of the temperature along the cell. See the LAMMPS help page.

## When the files are missing

A run fetches its `traj.xtc`, `ener.edr` and `topol.tpr` when it ends. The
panel says which file is missing and why: the task was set to **Leave
trajectory files on the machine**, the file was larger than the fetch limit
(500 MB unless the site sets another; fetch it with `ecce-fetch`), or the run
wrote no compressed trajectory (`nstxout-compressed` of 0). Runs made before
ECCE fetched these files keep them in the run directory only.

**Radial distribution** and **Density profile** work without the trajectory
file. They then use the frames ECCE itself stored for **Geometry Trace**, for
GROMACS, LAMMPS and ECCE-MD runs alike, and the panel says "From the N stored
frames". This is how the example calculations are analysed. These are often
fewer frames than the file has, so the curve is less smooth. Two or more
frames, each with its periodic box, are needed; without them the panel says
that there is nothing to analyse, and what to do. Atoms are then chosen by
element, or by the formula of their molecule (`molecule:H2O`).

## From the command line

`ecce-gmxanalysis <calculation folder> rdf --ref residue:NA --sel "residue:SOL & element:O"`
prints the same numbers; `rmsf --group molecule:Protein_chain_A --per residue`
gives the RMSF (`--fit` names another group to fit on, for instance the
protein when the group is its ligand);
`chains --group residue:PE` gives the chain size;
`hbond --ref molecule:LIG --sel molecule:Protein_chain_A` gives the hydrogen bonds
(`--distance` in nm, `--angle` in degrees, `--pairs` rows in the table); `--csv` writes the curves and `--json` everything.
`ecce-gmxanalysis --help` lists the analyses and their options.
