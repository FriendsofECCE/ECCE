# LAMMPS: classical molecular dynamics and minimisation

The **LAMMPS** code button runs classical simulations with LAMMPS: the atoms
move by a force field, without electrons. Use it for simple liquids and
crystals (Lennard-Jones, with charges if needed) and for clays and other
minerals (ClayFF, MINFF). LAMMPS comes with ECCE as a code pack, new after ECCE
9.7. If the button is missing, tick LAMMPS in **Edit > Preferences > Codes**.

Biomolecules and water at surfaces with the common force fields are set up more
completely for GROMACS; see [Your first GROMACS calculation](gromacs-first-calculation.md).

## Setting it up

ECCE does not contain LAMMPS. On Debian and Ubuntu, `apt install lammps`
installs the program `lmp`. Then, under **Tools > Register Machines...**, select
the machine, open the **Codes** tab, select **LAMMPS** (tick **Show hidden
codes** if it is not in the list) and press **Find**; see
[Machines](machines.md). A computer registered before LAMMPS was installed does
not get it by itself. ClayFF needs the LAMMPS packages KSPACE and MOLECULE,
which the Debian program has.

## Theory: which force field

- **LJ**: every pair of atoms interacts by a Lennard-Jones term, and by
  Coulomb's law when you give charges. In **Theory Details**, give each element
  its parameters, for example `Ar 0.238 3.405; Kr 0.318 3.65`: epsilon in
  kcal/mol, then sigma in Å. **Charges** are written `Na 1; Cl -1`,
  or `none` when the atoms are neutral; you have to say which. There are no
  bonds, so this theory is for atoms and ions, not for molecules. ECCE has no
  parameters of its own for this theory: an element you leave out is an error.
- **ClayFF** (Cygan and co-workers, 2004): layered minerals, hydroxides and the
  ions and water between the layers. The atom types and charges follow from the
  structure. The metal-O-H bend is off, as in the paper for bulk phases, or on
  with the 2004 or the 2017 (Pouvreau and co-workers) constants. Water is the
  flexible SPC model.
- **MINFF**: minerals with an angle term for each O-metal-O angle; choose its
  force constant. A mineral with water and MINFF runs with the
  force field **Molecular** instead, with **System from** set to *the structure shown, as a
  mineral (MINFF)*; see [below](#a-system-built-in-ecce).

ClayFF and MINFF need a periodic cell. If the structure has an atom the force
field does not know, ECCE says which type is missing and writes no input.

- **KremerGrest**: a melt of coarse-grained polymer chains; see
  [below](#a-bead-spring-polymer-melt).

- **Molecular**: molecules, water and ions with a force field such as AMBER, GAFF
  or OPLS-AA, prepared for GROMACS or built in ECCE; see
  [below](#a-system-prepared-for-gromacs) and [A system built in ECCE](#a-system-built-in-ecce).

- **ReaxFF**: a reactive force field; see [below](#reactions-with-a-reactive-force-field).
- **EAM**, **MEAM**, **Tersoff** and **StillingerWeber**: potentials for metals
  and semiconductors; see [below](#metals-and-semiconductors).
- **MachineLearned**: SNAP, ACE and MACE potentials; see
  [below](#machine-learned-potentials).

All values in the dialogs are in the units their labels give. **Unit style** only
chooses the units of the LAMMPS input: *real* (kcal/mol, fs, atm) or *metal*
(eV, ps, bar). ECCE converts, and the first lines of the input name the units.

## Run type

**Molecular Dynamics**, with the ensemble in **Runtype Details**:

- **NVE**: constant energy. The temperature is that of the start; a crystal keeps
  about half of it, because the other half becomes potential energy.
- **NVT**: constant temperature.
- **NPT**: constant temperature and pressure. The cell changes evenly
  (*isotropic*), each length on its own (*anisotropic*) or also its angles
  (*triclinic*; use this for a mineral with a tilted cell). With *triclinic* a
  cell with right angles may lean too: ECCE lets LAMMPS tilt it, as it must.

A time step of 0.5 fs suits structures with O-H bonds, 1 to 5 fs heavier atoms.

**Geometry** is a minimisation, with the cell fixed or relaxed.

The settings most runs need come first in Runtype Details. Those for special runs
(ramps, restraints, stretching, elastic constants, thermal conductivity, restart) are one
row each at the end; switch one on to see its details and what it needs.

### Several stages in one run

A structure from the Builder is seldom ready for a production run: atoms may be
too close, and the temperature and the density are not yet those you ask for.
**Stages before production** in Runtype Details prepares it in the same run. Each
stage is optional and they run in this order, as in a GROMACS study:

1. **Minimisation** removes the largest forces.
2. **Heating** (NVT) raises the temperature steadily from the one you give to
   the temperature of the run.
3. **Equilibration** (NVT or NPT) lets the system settle at that temperature.
   Choose NPT if the density has to adjust; it needs a periodic cell.
4. Production is the run itself, with the ensemble and the steps under
   **Molecular Dynamics**.

**Change the temperature during production** goes steadily from **Temperature**
to **Temperature at the end**, to melt or cool a sample for example. It
needs a thermostat, so NVE does not offer it.

The energies and the trajectory start at the heating and share one time axis; the
minimisation has no time and is only in the output file. **Speed Distribution** and
**Displacement** use the production stage only. So do the averages
in **MD Summary**, whose heading gives the time they are taken over ("Averages
over production, 20-100 ps"), and the average temperature in the Progress box
once production has begun. A run that stopped before production has no averages.

### Changing the temperature or the pressure

- **Change the temperature during production** (NVT and NPT) moves the thermostat evenly
  from Temperature to Temperature at the end: up to heat, down to cool.
- **Change the pressure during production** (NPT) does the same with the barostat, from
  Pressure to Pressure at the end.
- **Steps to hold after the change** adds a last stage at the end values. The averages in
  MD Summary are then those of the hold.

To heat, hold and cool in one run (annealing): Heat up first, Equilibrate for the time at
the high temperature, then a production that changes to the low temperature. A run that
continues another one can change or hold, not both.

### Position restraints

**Hold atoms near their start with springs** keeps chosen atoms close to where the run
begins, so that water and the cell settle around them.

- **Atoms**: *all heavy atoms but water and ions*, for a system prepared for GROMACS, or
  *atoms by number*, for example `1-20, 45`, counted from 1.
- **Force constant**: in kJ/mol/nm², 1000 as is usual for a protein.
- **Released**: *after equilibration* takes the springs away when production starts; *in
  four steps* takes away a quarter after each quarter of the equilibration; *never* keeps
  them. The first two need a stage before production, the steps an equilibration. A run that continues another keeps them only with *never*.

The energy of the springs is part of the potential energy while they act. The places stay
fixed when constant pressure changes the cell, so equilibrate the pressure with weak
springs or after the release. With *never*, a continued run
keeps the places of the first run if the same atoms are held; other atoms are tied to where the
continued run starts. Position restraints written in a GROMACS topology are not
read: use the folder of a run without them and set them here.

### GPUs

Set **GPUs** in the Launcher (the queue must have GPUs in Register Machines). The job
script asks the LAMMPS program how it was built and adds `-k on g N -sf kk` (KOKKOS) or
`-sf gpu -pk gpu N` (GPU package). A program built without either, such as Debian's own,
stops with one sentence. Register Machines, Codes tab, has a separate GPU program and
modules for LAMMPS. With KOKKOS use as many processes as GPUs. ECCE's authors have tested the
options that are written, not a run on a GPU.

### Restart files, and continuing a run

**Write restart files** in Runtype Details keeps the state of the run in its run
directory: `lammps.restart.1` and `lammps.restart.2` in turn while it runs, and
`lammps.restart.end` when it has finished.

To continue a finished or stopped run, duplicate the calculation and put the run
directory of the first one into **Continue from**, as a path on the machine that
runs LAMMPS; the last restart file there is taken. Naming one file works too.
**Steps** is then the number of steps to add. The stages before production are
left out, the velocities are kept, and the step numbers and the time go on. The
structure and the force field must be those of the first run. The cutoffs and the
Lennard-Jones correction are those of Theory Details, also if you changed them.

### Elastic constants of a crystal

**Elastic constants of the crystal** strains the cell a little, both ways, in six directions
and reads the constants from the change of the stress. It gives the whole 6 x 6 matrix, the
bulk, shear and Young's modulus of a polycrystal, and whether the crystal is stable.

- **At 0 K**: run type Geometry. Tick **Relax the cell as well as the atoms** too: a cell that
  is not at rest gives the constants of a crystal under pressure, and ECCE then warns. The
  atoms are relaxed again in each strained cell. This takes seconds for a small cell. The
  usual strain is 0.1 %.
- **At a temperature**: run type Molecular Dynamics, ensemble NVT. Let an equilibration with
  NPT find the size of the cell first. The steps of the production are shared by 13 cells
  (one at rest, 12 strained), and the first fifth of each is left out. The usual strain is
  1 %. The constants are isothermal. Look at the error beside each number: four times the
  steps halve it.

The cell needs its first edge along x and the second in the xy plane: the matrix is along
x, y and z. Atoms held fixed, a stretched cell and a temperature ramp are refused.

**MD Summary** has C11, C12 and C44 if the matrix is that of a cubic crystal, and the three
moduli (Hill). **MD Analysis**, *Elastic constants*, has the matrix with the errors, the
warnings and a second calculation from the energies (0 K); **Export** writes it as .csv.

Copper with the potential `Cu_mishin1.eam.alloy` gives 169.9, 122.6 and 76.2 GPa at 0 K, the
numbers its authors published (Phys. Rev. B 63, 224106, 2001).

### Thermal conductivity

**Thermal conductivity from** in the settings of the production has two ways. Both
need a cell that keeps its size: choose NVE or NVT, and find the size before it, in
an equilibration with NPT.

- **fluctuations** (Green-Kubo): the system is at rest, and the heat flux is written
  every few steps. The value is the integral of how long the flux remembers itself.
  Use it for Lennard-Jones and EAM potentials, and molecules without long-range charges.
  LAMMPS has no correct heat flux for Tersoff, Stillinger-Weber, MEAM and ReaxFF.
- **gradient** (Müller-Plathe): LAMMPS exchanges fast and slow atoms between two layers
  half a cell apart, along the longest side. That moves a known heat, and the slope of the
  temperature gives the value. It works for every potential. Bonds must not be rigid (set
  Constraints to *none*), and the cell needs right angles. Make the cell two to three times
  longer than wide.

**MD Analysis**, *Thermal conductivity*, shows the value in W/(m·K) and its error, and saves
the curve as `.csv`: the running integral with its plateau, or the temperature along the cell
with the fitted lines. It says so when the run is too short, when the integral is not level and
when the temperature difference is too large. The plateau is the mean of the integral
between W and 2W, where W is ten correlation times; you can choose other limits. **MD
Summary** shows the value from a gradient.

A liquid of 900 atoms needs about 10 ns for an error of a few per cent. In a crystal the
value from a gradient grows with the length of the cell: compare several lengths. In a metal
the electrons carry most of the heat, and they are not in the simulation.

### Stretching or shearing the cell

**Stretch, compress or shear the cell** changes the shape of the cell at a constant rate
during production; the stages before it are as usual. Set:

- **Along**: x, y or z; or xy, xz, yz for a shear. In xy the upper side of the cell (y)
  slides along x, and the strain is the tangent of the angle, at most 50 %.
- **Set by**: *final strain*, in per cent of the length at the start of production
  (negative: compression), or *rate*, the fraction of that length per ps.
- **Other directions**: *free* keeps them at zero pressure (in a shear all three lengths), *fixed* keeps their
  lengths.

The ensemble is NVT or NVE; the barostat of NPT would work against the stretching and is
refused. So are a structure without a periodic cell, a cell that leans along the chosen
axis, and a cell LAMMPS needs turned.

**Stress against Strain** (Properties) shows the stress along the axis in GPa, positive
when the cell pulls back. Each point is an average over the interval of the energies. The
file `lammps.stretch` in the run directory has the same averages with the cell lengths and
the whole pressure tensor. **MD Summary** gives the slope of a straight line through the
points up to 1 % strain: Young's modulus with the other directions free. With them fixed
the slope is a stiffness, which is larger, and it is named so. Fewer than five points in
that range give no slope: write energies more often. A shear gives the shear modulus. It is
meant for solids; in a liquid the shear flow would count as heat.

Example: copper (EAM, `Cu_mishin1.eam.alloy`, 256 atoms, 10 K, 30 ps to 3 % along x) gives
70 GPa. The published elastic constants of this potential, C11 = 169.9 and C12 = 122.6 GPa,
give 67 GPa. The difference is the bend of the curve: up to 0.3 % strain the slope is 67 GPa,
and in compression the slope up to 1 % is 64 GPa. At 300 K a cell this small is noisy: use
more atoms and a slower run. The rates of a simulation are far above those of a measurement.

### Atoms held fixed

Hold atoms where they are to let a few layers stand for the bulk below a
surface, or to keep a wall in place. Select them in the Builder and use
**Fix Atoms** in its constraints window; the Calculation Editor's note then
says that the run uses them.

- The held atoms do not move, in dynamics or in a minimisation. The others
  still feel them.
- The thermostat and the temperature in the results count the moving atoms
  only. The Speed Distribution counts every atom, the held ones at zero speed.
- The cell must keep its size: constant pressure (NPT), stretching and
  **Relax the cell** are refused, because the held atoms would be carried
  along with the cell or strained against their periodic images.
- Bonds, angles and torsions held in the Builder are left out of a LAMMPS
  input, and the note says so.
- A prepared system (Molecular) and the bead-spring melt take their atoms from
  elsewhere than the structure and refuse held atoms.

### Own input lines

A LAMMPS command ECCE has no setting for goes into **Own input lines** in Runtype
Details, several with `;` between them. They stay when other settings change, which an
edit of the finished input does not. To hold the lowest layer of a slab still, for
example:

    region low block INF INF INF INF INF 3; group low region low; fix hold low setforce 0 0 0; velocity low set 0 0 0

ECCE writes them at one place, between two marked lines: after the starting velocities
and before the first stage of the dynamics, so they act in every stage from there on,
but not in a minimisation before it. In a geometry calculation they come just before
the minimisation. Lengths, times and energies are in the units the input names in its
first lines. ECCE does not check that the commands are right: LAMMPS stops with a
message in the output if they are not. Commands that would change the run,
its clock or its table of energies (`run`, `timestep`, `thermo_style` and the like) are
refused. In a run that continues another, `velocity` in these lines changes the
velocities it goes on from. The bead model has no own lines.

## A system prepared for GROMACS

LAMMPS can run the molecules, water and ions that a GROMACS **Prepare** made,
with the same force field.

1. Prepare the system with GROMACS; see
   [Your first GROMACS calculation](gromacs-first-calculation.md). An Optimize
   or Dynamics made after it will do as well.
2. Make a LAMMPS calculation and choose the theory **Molecular**. It needs some
   structure, but the one shown is not used.
3. In **Theory Details**, give the folder of the GROMACS run under **Prepared
   system (folder)**. The folder has to be on the machine ECCE runs on; copy it
   there if GROMACS ran elsewhere.
4. Leave **Constrained bonds** at `h-bonds` for a time step of 2 fs. With
   `none`, use 1 fs or less. Water is rigid in both cases.
5. In **Runtype Details**, switch on **Minimisation** if the folder is that of a
   Prepare, and launch.

CHARMM proteins run with their torsion maps (CMAP).

**Constrained bonds**, *h-bonds*, holds every bond of a hydrogen. GROMACS goes by the first letter of
the atom's name: in a molecule from a topology file of your own, hydrogens named like `1HB` stay flexible there and
are held here.

**Cutoffs**: a force field is made for certain cutoffs. With **as in the GROMACS run (.mdp)**
ECCE takes the cutoff, the switch or shift and the correction beyond the cutoff from the
`.mdp` file in the folder; if there are several, from the newest. With **those given below**,
or if the folder has no `.mdp`, the values under **Range** are used: 10 Å with the
correction, unless you change them. A comment in the input says what is used, and
the Input Checker warns where it differs from the `.mdp`. Electrostatics are always
long-range (PPPM), also where the `.mdp` has a reaction field or a cut-off.
Calculations made before this choice existed have the values under **Range**;
check them if you compare densities or energies with GROMACS.

At the launch the calculation gets the atoms, bonds and cell of the prepared
system, so the Viewer shows what is run. Residue names are not taken over.
In a minimisation the constraints are off, and stiff springs hold the water:
its bond lengths can differ a little from the rigid ones.

ECCE writes no input, and says why, when

- the folder has no topology, or no structure with the same number of atoms;
- a force field file is neither in the folder, nor in an installed GROMACS, nor among
  the force fields that come with ECCE: the message names the file;
- the topology has a term that is not converted: water with five sites
  (TIP5P), hydrogens made virtual, position restraints that are switched on, or a second state for free energies;
- the time step is above 1 fs and a carbon has four hydrogens (methane, ammonium): LAMMPS can hold
  at most three bonds on one atom, so these bonds stay flexible.

Water with four sites (TIP4P, TIP4P-Ew, TIP4P/2005, OPC) runs with the `tip4p` styles
of LAMMPS. They place the fourth site themselves, so the calculation has three atoms per water,
with the charge of the fourth site on the oxygen. Energies and forces are those of GROMACS.
To compare the energy of one structure, give GROMACS the fourth site exactly: at step 0 it uses the
site as it stands in the `.gro` file, whose three decimals change the energy by 0.3 %.

### A system built in ECCE

LAMMPS needs no GROMACS for these systems: ECCE builds them on this computer, with
the force fields that come with it, each time the input is written. Choose the theory
**Molecular** and, in **Theory Details**, **System from**:

- *a box of molecules*: water, salt (that many Na⁺ and Cl⁻ each), Lennard-Jones atoms,
  or a molecule of your own (its `.itp`, with the `.gro` of one molecule of the same name
  beside it), one kind or two, packed at the density you give. Choose the force field and
  the water model; a molecule of your own must use that force field's atom types. The
  packing is the one GROMACS Prepare uses for a box of molecules. If not every molecule
  fits, the box holds fewer, the input says so in a comment and the Input Checker warns;
  lower the density, then equilibrate at constant pressure. A box of up to 100 000 atoms.
- *the structure shown, as a mineral (MINFF)*: the structure in the Builder with its
  periodic cell. An O with two H closer than 1.25 Å is a water and runs as the water model
  you choose; lone atoms of Li, Na, K, Rb, Cs, F, Cl, Br and I are ions; everything else
  is the mineral, typed by MINFF with the angle constant you choose. Nothing is moved,
  and nothing is added unless you ask for ions: **Mineral: add ions** *to neutralise*
  replaces waters by the cation you choose until the structure's total charge is
  cancelled (an anion for a positive charge); *to neutralise, with salt* also adds
  salt pairs at the concentration you give (mol/L, counted in the box volume), as
  GROMACS `genion` does. Each ion takes the place of a water at least the *minimum ion
  distance* (0.6 nm by default) from the mineral and from the other ions; the choice is
  the same every time. If too few waters are that far away, the build stops and names
  the distance: make it smaller or add water to the structure. The deck's comment says
  how many ions were added. Divalent ions (Mg, Ca) cancel only a charge they divide;
  the input then says what is left.
- *a GROMACS run folder*: as above; also any folder with `topol.top` and `conf.gro`, such
  as a builder writes.

A system built in ECCE has no `.mdp`: the values under **Range** are used. Proteins
need a GROMACS Prepare (pdb2gmx): build them there and name the folder.

### Martini beads

A Martini 3 system prepared for GROMACS, such as a lipid bilayer with cholesterol,
water and salt, runs in the same way: choose **Molecular** and give its folder. ECCE
sees that the particles are beads and then uses the settings Martini was made with:

- Lennard-Jones and reaction field up to 1.1 nm, with a relative permittivity of 15.
  The cutoff, the accuracy and the constraints in **Theory Details** are not used;
- a time step of 20 fs, a thermostat time of 1000 fs and a barostat time of 4000 fs;
- at constant pressure, a cell whose x and y change together and whose z changes
  alone (**semi-isotropic**), as a bilayer needs.

The last two have a box of their own at the end of **Runtype Details**. For a system that
GROMACS has not yet minimised, switch on **Minimisation** and **Equilibration**, and use a shorter
time step (2 to 5 fs) for the first run. Ordinary phospholipids can then use 20 fs.

The beads are drawn and named as for a GROMACS run, and the **MD Analysis** knows the
molecules by name. The energy of a structure is the same in both programs, term by
term. The total can differ by a constant for charged beads, which has no effect on the motion.

Cholesterol is kept as one rigid body, apart from its last bead. Refused, with the name of the
molecule: constraints that do not make one rigid body, virtual sites other than those
on three beads of such a body, and bonds that are not harmonic. Run those with GROMACS.
LAMMPS may warn that the "communication cutoff" is shorter than an estimate from the
bonds; for these systems the warning means nothing.

## Reactions with a reactive force field

In the other force fields a bond is a spring that never breaks. **ReaxFF**
works out from the distances, at every step, which atoms are bonded and what
charge each has, so molecules can break and form. Use it to see *which*
reactions can happen in a large, hot or interfacial system: combustion,
decomposition, corrosion, catalysis on an oxide.

What it cannot do:

- It holds only for the chemistry it was fitted to. Two force fields with the
  same elements can give different products; having the elements is not enough.
- Barriers and rates are rough. Check an important step with a quantum
  chemistry calculation.
- It has no electrons: no spectra, spin states or excited states.
- A run covers picoseconds to nanoseconds, so reactions are usually seen only
  at 1000 K and above. The fast products there need not be those at 300 K.

Choose theory **ReaxFF** and, in **Theory Details**, the **Force field**. The
list has the files that come with LAMMPS, each with its elements and purpose.
For another, choose *my own file* and give its path; it is stored in the
input. ECCE refuses a force field without parameters for one of your elements.

The time step is 0.25 fs; use 0.1 fs above about 2000 K, and never more than
0.5 fs. The bonds drawn in the structure are not used.

### A LAMMPS program with ReaxFF

The LAMMPS program must have the REAXFF package. The one of Debian 13 does not
have it; the job then ends with a message that says so. To see whether a program
has it (no output means that it has not):

```
lmp -h | grep REAXFF
```

The LAMMPS from conda-forge has the package, but not the force field files. On
the machine that runs the calculations, with conda installed
(Miniforge, `https://conda-forge.org/download/`):

```
conda create -n lammps -c conda-forge lammps
conda run -n lammps which lmp
conda run -n lammps lmp -h | grep REAXFF
```

The second command prints the full path of the program, for example
`/home/you/miniforge3/envs/lammps/bin/lmp`. Give ECCE this path as the LAMMPS
program of the machine, in the machine registration.

The force field files are in Debian's package `lammps-data`. On Debian, this is
all that is needed; ECCE looks in the folder where the package puts them:

```
sudo apt install lammps-data
```

On another system, or without `sudo`, unpack the package on a Debian machine and
copy the files to the folder where ECCE looks beside the program:

```
apt download lammps-data
dpkg-deb -x lammps-data_*.deb lammps-data
mkdir -p ~/miniforge3/envs/lammps/share/lammps/potentials
cp lammps-data/usr/share/lammps/potentials/ffield.reax* ~/miniforge3/envs/lammps/share/lammps/potentials/
```

If the files are somewhere else, set `LAMMPS_POTENTIALS` to that folder on the
machine that runs the calculations.

Dynamics also writes the molecules present, every so many steps as the
trajectory frames, to `lammps.species` in the run directory. The property panel
**Molecules Against Time** plots them: a curve for each kind of molecule.

In **Geometry Trace** the 3-D view draws the bonds of each frame, so you see
molecules break and form. LAMMPS writes these bonds itself (`lammps.bonds`): two
atoms are bonded when their bond order is above 0.3, as in the table of
molecules. A frame without them, for instance while the job runs, gets its bonds
from the distances. **Recompute bonds at each step** in the menu of the panel uses
ECCE's usual distance rule instead; it misses the stretched bonds of a hot gas.

## Metals and semiconductors

In these potentials the energy of a bond depends on the atoms around it, which a
sum over pairs cannot give. Use **EAM** for metals and alloys, **MEAM** for metals
and also silicon, **Tersoff** and **StillingerWeber** for silicon, carbon and
compounds such as SiC, GaN and CdTe.

1. In **Theory Details**, choose a **Potential**. Each line gives the file, its
   elements and the paper. The files come with LAMMPS.
2. The potential must have every element of the structure. If it does not, or if
   you choose none, ECCE writes no input and names those that do.
3. Choose the run type. A time step of 1 to 2 fs suits metals; use 0.5 fs with
   hydrogen. The cutoff and the units come with the potential.

To find the lattice constant, choose **Geometry** with **Relax the cell**. Compare
it with the paper before you use a potential for anything else: LAMMPS gives
these files as examples and does not guarantee them. `Al_zhou.eam.alloy`, for
instance, gives 4.08 A for aluminium (computed here); the measured value is 4.05 A
(Wyckoff, *Crystal Structures*, 1963).

`*_u3.eam` is a set for Ag, Au, Cu, Ni, Pd, Pt and their alloys. `library.meam`
describes one element at a time.

**My own file** takes a file from your computer and stores it in the input: for
EAM the forms funcfl, setfl (`eam/alloy`) and Finnis-Sinclair (`eam/fs`), which
ECCE tells apart. MEAM takes two files, a library and its parameter file. The
library must have one entry for each element, in the order the parameter file
counts them.

**Heating a crystal.** A perfect periodic crystal has no surface where melting can
start, so it stays solid well above its melting point. The temperature at which
it falls apart in a run is not the melting point.

The example *Thermal expansion of copper* (`packs/LAMMPS/examples/copper-expansion`
in the source) runs 500 atoms at four temperatures in about two minutes.

## Machine-learned potentials

These potentials are fitted to many quantum-chemical calculations. They come
close to that method for structures like the fitted ones, and can be far off for others.
A bond can break, as far as the fit covers it. Choose theory **MachineLearned** and,
in **Theory Details**, a **Potential**. The input names the elements in the order
of the structure; ECCE writes no input when a potential lacks one of them.

| Kind | What to choose | What LAMMPS needs | Tried by ECCE's authors |
|---|---|---|---|
| SNAP | from the list (Cu, Ge, In-P, Li, Mo, Ni, Si, Ta, W, W-Be), or your own `.snapcoeff` | package ML-SNAP | yes; energies agree with the published formula |
| ACE (PACE) | `Cu-PBE-core-rep.ace`, or your own `.yace` | package ML-PACE | yes, the copper potential |
| MACE | your own `.pt` file | see below | **no: only the input is written and checked** |

**The LAMMPS program.** The one of Debian 13 has none of these. The one from
conda-forge has ML-SNAP and ML-PACE; [ReaxFF](#a-lammps-program-with-reaxff) tells
how to install it. ECCE asks the program at the start of the job and, if it lacks the
potential, stops with a message that says what to install. The potentials in the list come
with LAMMPS (Debian: `lammps-data`).

**Your own SNAP** is two files with the same name, `.snapcoeff` and `.snapparam`,
in one folder; name the first. Many SNAP potentials were fitted together with a
ZBL repulsion between the nuclei. Then give its two distances in **ZBL repulsion**,
for instance `4.0 4.8`; without them the energies are wrong. The `.snap` file that
comes with a potential has them as `zblcutinner` and `zblcutouter`. For the
potentials in the list ECCE sets this itself.

**MACE.** The model you use with ECCE's [MLP code](mlp.md) (a `.model` file) must
be converted, on a machine with `mace-torch`:

```
mace_create_lammps_model my.model --format=mliap
```

Give the new `.pt` file as **My own file**, with its whole path **on the machine
that runs the calculation**: it is large, so ECCE does not copy it. LAMMPS must be
built with ML-IAP, PYTHON and KOKKOS, and its Python must have `mace-torch`. A model
converted without `--format=mliap` (no `mliap` in its name) needs the LAMMPS of
the MACE authors (ML-MACE). The MACE documentation describes both. If you have
no such LAMMPS, use the MLP code: it does dynamics with the same models.

A time step of 1 fs suits metals; use 0.5 fs with hydrogen. The viewer draws bonds from
distances; turn on **Recompute bonds at each step** when bonds change.

## A bead-spring polymer melt

The Kremer-Grest model shows how long chains move around each other without any
chemistry: each bead stands for a piece of the chain, beads repel each other, and
springs that cannot break or cross hold neighbours together. Choose theory
**KremerGrest** and give the number of chains, the beads per chain and the
density (0.85 is the usual melt). ECCE makes the chains itself; the structure in
the Builder is not used, but a calculation needs one, so draw a single atom. At
launch the chains take its place, and the calculation then holds what is run.

The model has **reduced units**: energies in ε, lengths in σ, the bead mass as 1
and time in τ. They are not kcal/mol, Å or fs, and the results are marked
*reduced LJ units*. The energies are per bead. The run is dynamics with a
Langevin thermostat, after a short push that removes the overlaps of the
starting chains.

**Geometry Step Plots** shows the temperature, pressure, energies and density.
**Geometry Trace** plays the run. Each chain has a colour of its own; with more
than eight chains the colours repeat. Distances measured in the Viewer are in σ,
and a bead has a radius of 0.5 σ. To see single chains, choose the style
**Stick**; to see how full the box is, **CPK**.

A copy of the calculation keeps the chains. Other codes and force fields cannot
take beads: the Calculation Editor says so and writes no input for them.

## Results

- **Progress** counts the steps and plots the temperature.
- **MD Summary** gives the final values and the averages of the energies, the
  temperature, the pressure, the volume and the density, in kJ/mol, K, bar, nm³
  and kg/m³. With a heating or an
  equilibration stage the averages are over production only; without, over all steps
  written, the warm-up included.
- **Geometry Step Plots** shows each of them against time.
- **Geometry Trace** plays the trajectory with its cell. ECCE keeps at most 101
  frames; every frame is in `lammps.lammpstrj` in the run directory. While the
  job runs, new frames are added about once a minute, and the step you are looking
  at stays. At most about 100 frames, or 10 MB, are sent then, spread over the
  whole run, so a large system shows fewer of them. When the job ends, the full
  set takes their place. A job you terminate keeps the frames that had arrived.

To let the first frame and the energies match one to one, use the same interval
for energies and trajectory frames.

LAMMPS wants the cell vector a along x and b in the xy plane. A cell drawn
otherwise is turned, with its atoms, and the results are shown turned.

## Example: does ClayFF keep the cell of kaolinite?

Purpose: compare the cell ClayFF gives kaolinite at 300 K and 1 bar with the
measured one. A force field that cannot hold the dry crystal is not worth
trusting for its surface.

1. In the Builder, open `Kaolinite_GII_0.0487.pdb` from the folder
   `data/minff/unit_cells` of the ECCE installation. In the Periodic Builder,
   replicate the cell 4 x 2 x 3 times (816 atoms).
2. Choose **LAMMPS**, theory **ClayFF**, run type **Molecular Dynamics**.
3. In **Runtype Details**: ensemble **NPT**, temperature 300 K, time step 0.5 fs,
   40000 steps, pressure 1 bar, barostat time 500 fs, cell changes
   **triclinic**, energies and frames every 400 steps.
4. Launch it on two processors.

The averages over the last 15 ps of the 20 ps, divided by the replication:

| | a (Å) | b (Å) | c (Å) | α (°) | β (°) | γ (°) |
|---|---|---|---|---|---|---|
| this run | 5.19 | 8.95 | 7.32 | 91.0 | 104.2 | 90.4 |
| ClayFF, Cygan and co-workers 2004 | 5.190 | 8.956 | 7.361 | 90.77 | 104.17 | 90.40 |
| the starting structure (measured) | 5.154 | 8.942 | 7.391 | 91.93 | 105.05 | 89.80 |

The cell stays within 1 % of the measured one, and within 0.6 % of the published
ClayFF cell: the force field holds the crystal, and the set-up gives the
published result. The pressure swings by thousands of bar from one step to the
next, as it does in any crystal this small; only its average means something.

## A finished run to look at: hydrogen burning

The example set **Reactive Molecular Dynamics** has a finished ReaxFF run: 40 H2
and 20 O2 molecules at 3500 K for 100 ps. Import it and open **Molecules Against
Time**: hydrogen and oxygen are used up, and water appears (33 molecules at the
end). Play the trajectory to see the bonds break and form. The run itself took
about an hour and a half, so it is stored; you need no LAMMPS to look at it.
