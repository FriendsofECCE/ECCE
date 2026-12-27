# ECCE-MD

ECCE-MD is a small program for classical molecular dynamics, meant for teaching:
some hundred to a few thousand atoms on the computer you are sitting at, with
nothing to install or register. It knows neon, argon, krypton, xenon, water,
methane, ethane, propane, methanol, Na⁺ and Cl⁻, and mixtures of them.

Use it to see how a gas, a liquid and a solid differ, how fast molecules move,
what surrounds a molecule in a liquid, and what temperature and pressure are in a
simulation. **It is not a research code**: for other molecules, solutions of
proteins, long runs or larger systems use GROMACS or LAMMPS.

To start: **File > New > ECCE-MD Calculation...** in the Organizer, build one
molecule or a crystal in the **Builder**, look at the settings in the **Editor**,
and click **Launch**. The machine is this computer; nothing has to be registered.

## The box

- A structure **with a cell** is simulated as it is, for example a crystal of
  NaCl. The cell must be rectangular and each edge at least twice the cutoff:
  repeat a small cell first.
- A structure **without a cell** is copied into a box. Build one molecule, and
  give the number of copies and the density in Theory Details. For a mixture,
  build one molecule or more of each kind: the whole structure is copied.
  Launching stores the filled box as the calculation's structure. It has a cell
  then, so for another number of copies start again from the molecule.

The force field parameters follow from the molecules; only the water model is a
choice. If ECCE-MD has no parameters for a molecule, ECCE names it and does not
write an input.

## Settings

| Setting | Default | |
|---|---|---|
| Water model | SPC/E (rigid) | or TIP3P (rigid), SPC/Fw (flexible, at most 1 fs; not with ions) |
| Cutoff | 9 Å | range of the direct forces |
| Copies, density | 500, 1.0 g/cm³ | only for a structure without a cell |
| Ensemble | NVT | constant temperature; NPT also constant pressure; NVE constant energy |
| Temperature, pressure | 300 K, 1 bar | in NVE the temperature at the start |
| Minimisation | on, at most 5000 steps | takes the strain out of the start; no time passes |
| Equilibration | on, a fifth of the run (0 steps means that) | before production, and not in its averages |
| Equilibration ensemble | NVT; NPT when you choose NPT for production | the density can only settle at constant pressure |
| Time step, steps | 2 fs, 50000 | together 100 ps of production |

For a gas, set the density and use NVT: at constant pressure a thin gas takes
very long to find its volume.

The atoms start on a regular lattice, are first moved to a nearby minimum of the
energy, and get random speeds that fit the temperature. A liquid needs a few ps to
forget the lattice. The equilibration is there for that: it comes first on the same
time axis, and the averages in MD Summary, the Progress box and the output, the
speeds and the displacements are of the production after it. A fifth of the run is not always enough: 125
water molecules started at 0.55 g/cm³ (300 K, 1 bar, 20 ps of production) averaged
0.89 g/cm³ without equilibration, 0.96 after 4 ps of it and 1.00 after 16 ps. Look at the
density against time (MD Analysis, Energy terms), and lengthen the equilibration until
production starts level.

For the energies to be stored with the trajectory, save both equally often and
at most 101 times: 50000 steps with an interval of 500 for each. The trajectory also
says how many box lengths each molecule has crossed, so the displacement of a gas is
right however far apart the frames are.

While the job runs, **Geometry Trace** plays the frames computed so far. New frames
are added about once a minute, and the step you are looking at stays. At most about
100 frames, or 10 MB, are sent then, spread over the whole run, so a large system
shows fewer of them. When the job ends, the full set of up to 101 frames takes their
place. A job you terminate keeps the frames that had arrived.

In a system of more than 1000 atoms, atoms and bonds are drawn with fewer facets while a
trajectory, scan or path plays, so that it runs smoothly; the full drawing returns about
half a second after it stops, and pictures you save are always drawn in full.

## What to look at

| Panel | What it tells |
|---|---|
| Trajectory in the Viewer, with [its box](viewer-panels.md) | do the atoms stay, wander or fly? |
| [MD Analysis](md-analysis.md), radial distribution | how many neighbours there are at each distance, compared with atoms spread at random (1) |
| MD Analysis, energy | temperature, pressure and density against time |
| [Displacement (MSD)](md-speeds-and-diffusion.md) | how far the atoms get; a straight line means diffusion, a flat one a solid |
| [Speed Distribution](md-speeds-and-diffusion.md) | the speeds, with the Maxwell-Boltzmann curve |

The pressure of a small box varies by a hundred bar or more from one moment
to the next. Only its mean over the run has a meaning.

## Five runs for a class

Each starts with a minimisation and an equilibration of a quarter of the steps in the
table (set it: the default is a fifth), which come on top of them. The times are for a computer with 4 cores, using 2 of
them. The three argon runs have the same 256 atoms. The numbers are means of eight runs
that differ only in the random start. Finished runs come with ECCE: **File > Open Example
Calculations > General Chemistry**, topic Gases, liquids and solids.

| Run | Set up | Time | What came out |
|---|---|---|---|
| Argon gas | one Ar atom; 256 copies, 0.032 g/cm³, 300 K, 200000 steps | 5 s | g(r) has one low peak (1.6 at 3.9 Å), then 1; the displacement curves up, then straightens; 19.6 bar (ideal gas: 20.0) |
| Argon gas at 120 K and at 1000 K | as Argon gas, at 120 K or 1000 K | 5 s | the speeds of one box at three temperatures: mean speeds of 251, 397 and 724 m/s (Maxwell-Boltzmann: 252, 399 and 728 m/s) |
| Liquid argon | one Ar atom; 256 copies, 1.38 g/cm³, 90 K, 80000 steps | 8 s | peak of 2.8 at 3.7 Å with 12 neighbours, no order far away; straight line, D = 2.1 × 10⁻⁵ cm²/s |
| Solid argon | cubic close-packed crystal, edge 5.33 Å, 4 × 4 × 4 cells; 40 K, 80000 steps | 10 s | separate peaks to the edge of the box, 12 neighbours; flat line, atoms move 0.4 Å |
| Liquid water | one H₂O; 216 copies, NPT, 298 K, 1 bar, 40000 steps | 2 min | 1.00 g/cm³; O to O 2.8 Å with 4 to 5 neighbours; D = 2.5 × 10⁻⁵ cm²/s |
| Four noble gases | Ne, Ar, Kr and Xe, 6 Å apart; 256 copies, 0.055 g/cm³, 300 K, 200000 steps | 14 s | mean speeds 558, 399, 276 and 220 m/s: the lighter, the faster, by the square root of the mass |

Together the argon runs show what gas, liquid and solid mean for atoms: use
**Compare...** in the Displacement panel to draw one over another. The speeds
do not tell the three apart: they depend on temperature and mass alone. To see the
temperature, open Speed Distribution of argon_gas_120K and use **Compare...** to draw
argon_gas and argon_gas_1000K over it: as T rises the peak moves to higher speeds and
the curve broadens; the mean speed grows as √T.

For the teacher: another random seed gives another run, with the same picture. In
eight runs the diffusion coefficient of the gas, of the liquid and of water varied by
about 5 % from run to run. The runs show neither boiling nor melting: the box repeats
itself and has no surface, and with NVT its size is fixed.

## Beads

A bead stands for a group of atoms, for example a few monomers of a polymer or a part of
a lipid. The two bead models are for questions of shape: how chains coil and how lipids
form a membrane. Choose one as the theory:

- **KremerGrest**: chains of equal beads. Bonded beads are held by a spring that cannot be
  longer than 1.5 σ, all others only repel each other.
- **CookeLipid**: lipids of one head and two tail beads. The tails attract each other, which
  stands for water driving them together.

All numbers are in the model's own units: length in σ (the size of a bead), energy in ε,
temperature in ε/k and time in τ. They have no fixed value in nm, kJ/mol or ps, so ECCE
shows none. Energies are per bead. The beads come from the settings. The calculation still
needs a structure in the Builder, which can be any molecule; the beads replace it at launch.

A polymer melt:

1. Set the theory to KremerGrest and the run type to Molecular Dynamics.
2. In Theory Details, set the chains (50), beads per chain (20) and density (0.85).
3. Launch. The chains start through each other and are pushed apart before the first step.
4. Play the frames in Geometry Trace. The end of the output has the bond length and the
   mean square end-to-end distance and radius of gyration of the chains.

A membrane:

1. Set the theory to CookeLipid and the run type to Molecular Dynamics.
2. Keep 164 lipids in a box of 10 × 10 × 16 σ. Start from **random places** to see the
   membrane form, or from a **ready bilayer** to see it move.
3. Launch with 50000 steps at temperature 1.1.
4. Play the frames. Heads are red, tails yellow. The membrane may lie in any place of the box.

[MD Analysis](md-analysis.md) works in the same units for both models: the radial distribution,
the density along an axis, and the energies, temperature and pressure against time. Select all
beads with `element:X`, or one kind with `atom:head` or `atom:tail`. In a melt the first
peak of g(r) lies at the bond length, about 0.97 σ. The Speed Distribution and Displacement
panels are not offered, because their axes are in m/s and nm². The mean speeds and the
diffusion coefficient of the chains or lipids, in σ and τ, are in the file `ecce_md.out` of
the run directory.

From random places these defaults gave a membrane in three runs of three. In a larger
box the lipids can stay in a tilted or branched sheet. The averages leave
out the first fifth of the steps.

The beads have no chemistry, no charges and no water, and the time in τ is not the time
of a real polymer or lipid. For a real substance use atoms.

The models are from K. Kremer and G. S. Grest, *J. Chem. Phys.* 1990, 92, 5057
(doi:10.1063/1.458541), and I. R. Cooke, K. Kremer and M. Deserno, *Phys. Rev. E* 2005,
72, 011506 (doi:10.1103/PhysRevE.72.011506).

## What it leaves out

Atoms are points with fixed charges that follow Newton's equations. No bond breaks or
forms, and quantum effects are missing, which matter for light atoms and
at low temperature.
