# Preparing a protein for GROMACS

A GROMACS MD study starts with a **GROMACS MD Prepare** task. It turns a
protein structure into what the later tasks need: a topology, a structure in a
box of water, and restraints. The tasks after it find those files on their
own, so nothing has to be attached to them.

## Make the task

1. In the Organizer, select a GROMACS MD study and choose **File > New >
   GROMACS MD Prepare...**. It is the first task of the study.
2. Choose **GROMACS MD Prepare Editor** in the Tools menu.

If the structure is to come from the Builder, draw or import it in the Builder
first. A protein needs hydrogens only if you clear **Ignore hydrogens**.

## The editor

**Structure**

- **Source:** *Protein (pdb2gmx)*, *Mineral*, *Box of molecules* (gases,
  liquids, ice, a salt crystal; below) or *Coarse-grained (Martini 3)*
  (a lipid membrane, below). Choosing the mineral
  hides the settings that belong to a protein (structure, force field,
  histidines, box type); see "A mineral" below.
- **Structure:** *from the Builder* uses the structure of the task, as it is
  when you launch. *PDB file...* asks for a file and stores a copy in the
  task, so later changes to the file do not matter. **Browse...** chooses
  another one.

**Force field**

- **Force field:** the force fields that come with GROMACS. *Other (GMXLIB)*
  takes the **Directory name:** of a force field folder (without `.ff`) that
  GROMACS finds in its library or in the folders named by `GMXLIB`.
  **Import...** adds a force field folder (`<name>.ff`) or a zip file holding
  one to your library; its files travel with the job.
- **Water model:** only the water models the chosen force field offers are
  listed. For a protein, TIP4P-Ew and TIP5P (Ewald) are not among them, because
  `pdb2gmx` does not take them; for a box of molecules they are. AMBER force fields start with TIP3P, CHARMM27 with TIP3P, OPLS-AA
  keeps TIP3P if it is chosen and otherwise offers TIP4P first, and the GROMOS
  force fields offer SPC and SPC/E.
- **Histidines:** automatic. A histidine already named HID, HIE or HIP in the
  PDB file keeps that name; otherwise pdb2gmx chooses.
- **Ignore hydrogens in the PDB** (on by default): pdb2gmx builds the
  hydrogens itself, with the names its force field uses.
- **Merge chains into one molecule** (on by default).
- **Capped ends:** a chain that starts with an acetyl cap (ACE) or ends with
  a methylamide (NME, NAC, CT3, NMA) or amide (NH2) cap gets no charge at that
  end; the output names each capped end. All other ends are charged. The atom
  names of the cap may differ from those of the force field. Not every force
  field has every cap: GROMOS has ACE and NH2 but no methylamide.
- **Names at free ends:** some files call the two oxygens at the end of a chain
  O1 and O2, or OT1 and OT2. ECCE renames them to O and OXT, which every
  force field accepts, and the output lists what was renamed. Atoms of ligands
  keep their names. If you keep the hydrogens of the file, HT1 to HT3 or HN1 to
  HN3 at the start of a chain become H1 to H3. An acid hydrogen at the end (HXT
  or HO) is not accepted then: remove it, or let pdb2gmx ignore the hydrogens.

**What Prepare looks for in the protein file**

Your file is never changed. ECCE changes the copy it gives to GROMACS and says
so in the output. Verify shows the same text before you launch.

- **Missing residues.** Many PDB files lack a loop. GROMACS would join the two
  sides with a bond, however far apart they are. ECCE warns, for example
  "Between GLY 45 and SER 52 of chain A, 6 residues are missing (1.90 nm)", and
  ends the chain there. Both sides then have free, charged ends. This is good
  enough if the gap is far from what you study. If not, build the loop in
  another program, or cap the two ends, before you prepare the system. The same
  is done for two molecules that follow each other without a chain name, and
  for a strand of DNA or RNA. There the phosphate after the gap is left out, as
  at the start of any strand.
- **DNA and RNA:** use an AMBER force field or CHARMM27; OPLS-AA and GROMOS
  have no nucleotides. The strands get their 5' and 3' ends.
- **A chain cut by the wall of its cell** is put together again, and a ligand
  bonded to it goes along.
- **Charge states.** If the file has hydrogens, they decide: a histidine with
  both ring hydrogens, a protonated Asp or Glu, a neutral Lys. This also holds
  when *Ignore hydrogens* is on. The output lists these residues. Without
  hydrogens GROMACS chooses. Some force fields lack a state, for example AMBER
  for a protonated Asp at the end of a chain; ECCE then warns.
- **A Cys or Lys bonded to a ligand** keeps its usual state, and ECCE warns:
  GROMACS makes the bond to the ligand only if the force field knows it.
- **Alternate locations.** Where a residue lies in two places (A and B), one
  place is used for the whole residue: the first that has all its atoms.
- **Several models.** Only the first is used, and ECCE warns. The models of an
  NMR structure are versions of one molecule; those of a biological assembly
  are its parts, so join them into one model first.
- **A disulfide bridge between two chains** needs *Merge chains into one
  molecule*. ECCE warns if that is off.
- **A Cys or His at a metal ion** such as zinc: GROMACS makes no bond to the
  metal and does not look at it when it places hydrogens. ECCE warns.

**Box and water**

- **Box type:** rhombic dodecahedron (the default, with the fewest water
  molecules for a given distance), cubic, truncated octahedron or triclinic.
  *The structure's own cell* takes the cell you see in the Builder as the box
  instead, and leaves the structure where it is in it. **Verify** and Launch
  warn when the structure has no cell, or when the molecule comes closer than
  1 nm to its own copy in the next cell.
- **Distance to edge:** the least distance between the protein and the box
  edge, in nm. The default is 1.0 nm.

Water that is already in the PDB file is kept:

- **A few waters**, as in a crystal structure: the box is made as set above and
  filled round them. They count as part of the protein when the box is sized
  and centred, and ions replace only the added water. The output file says, for
  example, *Water molecules: 53 kept from the file, 9812 added.*
- **A full box of water**, for example from Build > Solvate: the structure keeps
  its cell and gets no more water. Box type and distance do not apply.

The waters must have a name GROMACS knows (HOH, SOL or WAT). Waters named TIP3
stop the task: rename them to HOH, with the oxygen named O.

**Ions**

- **Neutralise with counter-ions:** ticked by default, so the system ends with
  net charge zero. Untick it to keep the net charge of the structure, for
  example a single ion in water; the tasks after the Prepare then do not stop
  at GROMACS's warning about a charged system.
- **Salt concentration:** added on top, in mol/L. The default is 0.15. Give
  0 to neutralise only (or, with Neutralise unticked, to add no ions).
- **Minimum ion distance:** how close an ion may be placed to the solute and
  to other ions, in nm (`genion -rmin`). The default is 0.6 nm; lower it when
  genion stops with "No more replaceable solvent", as in a thin water layer.
- **Positive ion:** sodium or potassium. **Negative ion:** chloride. For a
  mineral the lists are longer (see below).

Save with the **Save** button, or let Launch save for you.

## A mineral

*Mineral* prepares a clay or other mineral. The topology is built on your computer when you press **Build topology**, and
is stored in the task; Launch then only adds water and ions.

- **Force field:** *MINFF* (the default) or *ClayFF*. ClayFF has its own
  parameters, flexible SPC water and no O-M-O angles, so it has no
  **Parameters**, **O-M-O angle constant** or **Ion parameters**; it has an
  **M-O-H bend** (*None*, *Pouvreau 2017 (Al, Mg)* or *Cygan 2004 generic*)
  and a **Rigid water** box instead.
- **Mineral from:** *a unit-cell file* (below), or *the Builder (with its
  water and ions)*: the structure in the Builder, for example a Layer Builder
  stack with water and Na+, Ca2+ or Mg2+ between the layers, is used as it is,
  with its cell. The mineral atoms get their MINFF types as one molecule
  (MIN), each water becomes a water of the chosen water model (SOL) and each
  ion one of MINFF's ions (Na, Ca, Mg, ...), with the ion parameters chosen
  below. **Unit cell**, **Repeat**, **Substitutions** and **Random seed** do
  not apply, and no water layer is added. The job adds ions only when the
  structure's total charge is not zero (it says so in its output). Build
  topology again after changing the structure in the Builder.
- **Unit cell:** a `.pdb`, `.gro` or `.cif` file of the mineral's unit cell,
  with its cell. **Repeat (a b c)** repeats it along the cell axes, for
  example `4 3 3`. A layer or a stack drawn in the Builder, saved as a PDB
  file with its cell, works too. The order of the atoms in the file and the
  choice of the cell's axes make no difference to the bonds and angles.
- **Substitutions:** atoms replaced at random, as `FROM,TO,COUNT` separated by
  semicolons. `Al,Mgo,4` puts four Mgo in place of Al, which gives the layer a
  charge of -4. **Random seed** makes the draw repeatable.
- **Parameters:** the general set (GMINFF), or the set tailored to one mineral
  (TMINFF), whose name you give, for example `Montmorillonite`. **O-M-O angle
  constant** is the force constant of the angles in the mineral, in
  kJ/mol/rad2.
  As MINFF prescribes, ECCE takes the equilibrium value of each angle, except
  the metal-O-H angles (110 degrees), from that same angle in the structure you
  build from, without averaging. Energies of topologies built in different ways
  or from slightly different coordinates can therefore not be compared.
- **Ion parameters:** (MINFF only) the set fitted to the hydration free energy
  (HFE) or to the ion-oxygen distance (IOD), for the chosen water model.
- **Water model:** the water models of MINFF. The ions in the topology are the
  ones that match it.
- **Build topology** runs the build, and says how many atoms the mineral has,
  its charge, and whether some atoms found no MINFF type. Press it again after
  changing any of the settings above; the stored files are the ones of the
  last build. ECCE 9.7.1 and older gave wrong angles when the first atom of the
  file was an ion between the layers (potassium in muscovite, for example):
  build such a mineral again.

The mineral keeps its cell. **Water layer above the mineral** (0 by default)
makes the cell longer along its third axis (c) by that many nm and fills the
new space with water, so the mineral should be one block along c, which the
build arranges. With no water layer, no water is added; a charged mineral then
keeps its charge and the later tasks need grompp's warning about a net charge
to be allowed.

**Ions:** with a water layer, the charge of the mineral is neutralised by
counter-ions chosen from the force field's ions (for MINFF sodium, potassium,
lithium, calcium, copper(II) and others); the salt concentration is added on top, 0 by default.

The job has the same four steps as for a protein: the first reads the stored
mineral instead of running pdb2gmx. The tasks after it run with periodic
molecules switched on, because the mineral is bonded across the cell.

## A box of molecules, ice or a crystal

*Box of molecules* makes a system without a structure file. Choose one or two
kinds of molecules, how many, and the density or the box edge. They are placed
at random in a cube when you launch, on your own computer, each molecule whole
and apart from the others. The panel shows the box that follows from the
numbers, or what is wrong with them. If the molecules do not all fit, the box
holds those that did, and Launch warns before the job is submitted, with how
many of which kind fit. You can launch anyway, or choose a lower density, a
longer edge or fewer molecules.

The first kind can also be a crystal, which is built molecule by molecule:

- **Ice (Ih)** is ordinary ice. **Unit cells** gives its size along x, y and z;
  one cell is 0.45 × 0.78 × 0.74 nm and holds 8 molecules, and z is the
  hexagonal axis. The density is 0.92 g/cm³. Each oxygen atom has two hydrogen
  atoms of its own and accepts two from its neighbours; which neighbours is
  random, as in real ice, with a total dipole of zero.
- **NaCl crystal** and **KCl crystal** are cubes or blocks of the solid salt.
  **Water on each side** is the thickness of water round it. With 0 there is
  no water, and the crystal goes on without end in all directions. Water molecules
  that `gmx solvate` places between the ions are removed; the output says how many.

**Water model.** Ice sets the water model to *TIP4P/Ice*, which was made for ice
and melts near 270 K, close to the real 273 K. Most other models melt lower:
SPC/E near 215 K. TIP4P/Ice has a fourth site that carries the negative charge,
0.0158 nm from the oxygen. ECCE writes its topology, so GROMACS need not know it.

**Salt in water.** Whether the crystal dissolves, and how fast, depends on the ion
parameters of the force field as much as on the water. The ions that GROMACS has in
its AMBER force fields attract each other too strongly: NaCl crystals form in
solutions above about 1 mol/L and KCl above about 0.2 mol/L, where the real salts stay
dissolved (Joung and Cheatham, *J. Phys. Chem. B* 2008, 112, 9020). Use them to look at the crystal, its surface and the water
on it, not for a solubility.

**Vacuum along z** adds empty space to the box, for a slab with two surfaces: ice
or a liquid in contact with its vapour. A slab needs three settings in the runs that
follow:

1. Constant volume. Under constant pressure the box shrinks until the vacuum is gone.
2. No dispersion correction, because it assumes the same density everywhere.
3. A wide vacuum, at least twice the thickness of the slab. The electrostatic
   forces (PME) are calculated for a system repeated in all three directions, so
   the slab feels the dipole of its copies above and below; distance makes this small.

ECCE says this in the panel and in the output, and **Verify** reminds you when a later
run of a slab lacks one of the three. It does not change the settings.

Run Optimize next. Start ice at the temperature you want to study, for example
250 K, and look at g(r) of the oxygen atoms: ice has sharp peaks at 0.276 nm and
0.45 nm with almost nothing between them; in liquid water the space between fills up.

The surface of an ice slab is the basal face, across the hexagonal axis. Its outer layer
becomes disordered far below the melting point, as on real ice: at 250 K with TIP4P/Ice
molecules of the outer layer on each side begin to leave their places within about 0.1 ns,
and the layers inside stay ice.
Measure the thickness from the density along z, between the points of half
the density inside. The distance between the highest and the lowest molecule grows
as soon as one molecule climbs onto the surface.

## A membrane of beads (Martini 3)

*Coarse-grained (Martini 3)* builds a lipid membrane in salt water. About four
heavy atoms are one bead, so a small computer can follow a membrane for tens of
nanoseconds.

1. Under **Start** choose *ready bilayer*, or *random mixture (assembles
   itself)* to watch the membrane form (see below).
2. Choose up to four lipids and the share of each. If the shares do not add up
   to 100 %, the message area says so; ECCE then takes them as parts of the
   whole.
3. The two halves of a membrane are its leaflets. For a membrane whose leaflets
   differ, choose **The lower leaflet: each its own** and its lipids.
4. Check the size, the water, the salt and the temperature. The membrane should
   be fluid: DPPC needs about 323 K.
5. Press **Build**, beside **Source**. **What was built**, below the settings,
   shows the number of lipids, water and ions, and what to cite. In a wide
   window it stands beside them. The Viewer shows the beads.
6. Save and launch. If you change a setting later, the text says so and
   **Build** gets a red frame: build again.

![Prepare with a membrane of two lipids](img/gromacs-prepare-martini.png)

Martini needs other settings than atoms do: longer time steps, other cut-offs
and another treatment of charges. The Optimize, Equilibrate and Dynamics
tasks take them from the topology (see *The tasks after it*).

### Watch lipids assemble themselves

With **Start:** *random mixture (assembles itself)*, the lipids and the water are
put at random into a cube. In water the lipids gather with their tails together,
and often they end as a bilayer.

1. Choose the lipids as above. The cube holds twice the number under **Lipids in
   each leaflet**. A good first try is 64 DPPC, 12 water beads per lipid, no salt
   and 323 K.
2. Press **Build**, save and launch. Then launch Optimize, Equilibrate and
   Dynamics. Equilibrate is short (0.1 ns): the loose box closes.
3. Dynamics is 150 ns. For 3000 beads that is roughly 2 hours on two processor
   cores of a desktop computer; **What was built** gives the time for your system,
   and **Verify** shows the same text.
4. Open the Dynamics task in the Viewer and play the trajectory. Look for
   small clusters, then a slab with a hole or a bridge of lipids, then a closed
   bilayer. It may lie along any side of the box.

Not every start ends in a bilayer. Run longer, or change **Number of the start**
and build again: another number gives another mixture. Less water makes a
bilayer more likely.

The pressure is the same in all directions and the box stays a cube. The area per
lipid is therefore not that of a membrane at rest: for area and thickness, start
from a ready bilayer.

[A membrane, step by step](gromacs-membrane.md) takes a DPPC membrane through
all tasks to its area per lipid and thickness.

## What the job does

Launch runs four steps, and the output file tells which one is running
(*step 1/4* and so on):

1. `pdb2gmx` builds the topology with the force field and water model.
2. `editconf` puts the protein in a box of the chosen type and size.
3. `solvate` fills the box with water of the chosen model.
4. `genion` replaces water molecules with ions to neutralise the system (if
   ticked) and to reach the salt concentration.

A task that stops says why, in the words of the GROMACS tool that stopped.
The most common reasons are atoms missing from a residue in the PDB file and a
residue name the force field does not have.

When the task is complete, its results are the topology, the structure in the
box, the position restraints and `chemsys.pdb`.

## Without GROMACS on your own computer

You don't need GROMACS on the computer ECCE runs on, for example a Windows laptop. The compute machine needs it.

| Step | Without GROMACS here |
|:--|:--|
| Choosing the settings, a mineral, a box of molecules, a membrane of beads | works, ECCE does it |
| **Verify** | works; ECCE checks the settings and says about how large the system will be: box, waters, ions, atoms, charge |
| GROMACS's own check of the protein (`pdb2gmx`) | at Launch, on the compute machine, before the job is submitted; also for chains with capped ends, strands of DNA or RNA and neutral Asp or Glu |
| Topology, box, water and ions | in the job, on the compute machine |
| Attaching a topology you already have | works; a force field that comes with GROMACS is taken from the compute machine |
| Restraints on a chain, groups | works, ECCE does it |
| Optimize, Equilibrate, Dynamics, umbrella windows | in the job; the input is checked on the compute machine first |
| RMSD, radius of gyration, energy terms, g(r), WHAM | works, ECCE does it |
| Charge density; g(r) and density in a box that is not periodic in all three directions | needs GROMACS on your own computer |

If the check on the compute machine finds an error, Launch shows it in GROMACS's words and asks whether to go on. For a
missing atom it also names the residue and the chain as your PDB file does. If the
check can't run there, Launch says so and submits the job.

## What the results show

**Progress.** While the job runs, the Progress box of the Organizer shows a
*Prepare* stage with the step under way (*step 3 of 4 · solvate*) and a bar
that fills as the steps finish. The steps are named *pdb2gmx*, *box*,
*solvate* and *ions*. When the task has finished the box keeps the stage. A
task that stopped says at which step.

**Summary.** A complete task lists, under the Progress box, the number of atoms,
protein residues and water molecules, how many positive and negative ions were
added, the net charge before and after the ions, and the type and size of the
box. The numbers are taken from the files and messages of the GROMACS tools, not
counted again by ECCE. The same values are properties of the task: in the Viewer
they are listed in **Calculation Summary**, under **Run Statistics** (number of
atoms, protein residues, water molecules, ions added, net charge before and
after, box lengths and angles).

**The box in the Viewer.** Open the finished task in the Viewer to see the
solvated protein. Choose **Tools > Periodic Builder** to draw the cell around
it; its lengths and angles are listed there. A rhombic dodecahedron or a
truncated octahedron is a slanted cell, so its angles are not 90 degrees: the
dodecahedron made here has angles of 60, 60 and 90 degrees.

## The tasks after it

Optimize, Equilibrate and Dynamics tasks added after a Prepare in the same
study start from its structure and topology, and use its position restraints.
Nothing has to be attached to them. To run a later task from a different
structure, attach that structure to the task as usual.

Some force fields need settings of their own: Martini 3, GROMOS and CHARMM36
([which settings](gromacs-md-settings.md)). The topology then names them, and each task takes them over when you open its
editor, if you have changed nothing there. The message area says so, and
you see the values on the tabs: cut-offs, constraints, time step, number of steps, groups,
temperature and pressure; the rest is under **Extra .mdp lines**. You can
change them. Once you have, ECCE leaves your settings alone, also when you
build the system again. To get the topology's settings back, press
**Reset All**.

**Verify** and Launch tell you when a run has other settings than its force
field is made for. You can run it anyway. **Verify** also works before the
Prepare job has run: it then checks the system as you built it.

## Limits

- Proteins, minerals, boxes of molecules and coarse-grained membranes only.
  Ligands and force fields built by ECCE are not
  offered yet.
- A single amino acid on its own (glycine, for instance) cannot be prepared:
  pdb2gmx needs a chain.
- GROMOS force fields make `grompp` print one warning about the parametrisation;
  ECCE allows it.
