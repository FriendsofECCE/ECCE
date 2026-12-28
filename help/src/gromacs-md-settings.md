# GROMACS MD: run settings

The task editors of a GROMACS MD study (Optimize, Equilibrate, Dynamics)
write the run-control file, the `.mdp`, from their pages. The **Run settings**
page holds what the other pages have no field for. Every setting starts off,
and a task that leaves them alone gets the same `.mdp` as before.

## Run control

The **Run control** page holds the run itself: for a minimisation the
maximum steps, the first step and the force at which it stops; for
Equilibrate and Dynamics the ensemble, temperature, time step, steps,
thermostat and barostat times, pressure, a temperature change during the
run, and the output. It is the same set of settings, in the same units,
as the run types of LAMMPS and ECCE-MD: times in fs, pressures in bar. The
`.mdp` gets them in ps and bar, converted when it is written.

- **Energies every (steps)**: 0 writes about a hundred lines over the run.
  **Trajectory frame every (steps)**: 0 writes no trajectory.
- **Change the temperature during production** ramps the thermostat from
  the temperature to the temperature at the end. The change starts at the
  time given and ends **Steps to hold after the change** before the end of
  the run; the rest of the run stays at the final temperature. It moves with
  the run when the steps or the time step change.
- **Start**: go on with the velocities of the task before (otherwise new
  velocities at the temperature), the start time (see *Continuing a run*),
  and removing the motion of the centre of mass.

Settings GROMACS does not have are not on the page: there are no stages
(the tasks of the study are the stages), no random seed, and no pressure
change during the run. Cell changes (the coupling type), the barostat and
pulling are on the Run settings page.

A calculation made before this page opens with its own values, and its
`.mdp` stays the same until one of them is changed. One that has a barostat
without a thermostat, which the page cannot show, is refused by **Verify**
and at launch: choose NPT, NVT or NVE.

## Defines and position restraints

- **Defines:** flags for the topology's preprocessor, for example
  `-DFLEXIBLE -DOPC3_IOD_LM`. They are written as the `define` line.
- **Restrain positions:** adds `-D<name>` to the defines, unless they already
  hold it. The name is `POSRES` until you change it (a topology may call its
  restraints `POSRES_noH`, for instance); the topology has to use that name
  around its `[ position_restraints ]`. When constant pressure is on as well,
  `refcoord-scaling = com` is written, which GROMACS asks for with restraints
  and a barostat.

Every task of the study has its own settings, so the restraints of a
minimisation are not carried into a later run unless you set them there too.

## Groups by residue name

Centre-of-mass removal and the thermostat can act on groups of the system
instead of on all of it. The page is for Equilibrate and Dynamics tasks.

1. Write one group per line as `name = residue names`, for example

   ```
   MMT = MMT
   Water_and_ions = SOL Cu
   ```

   or press **One group per residue name**, which makes a group of each
   residue name in the starting structure of the task, or **One group per
   molecule (chains)**, which makes a group of each molecule.
2. Choose **System** or **Defined groups** for the centre-of-mass removal
   groups and for the thermostat groups. Each is chosen on its own.

With the thermostat on the defined groups, the relaxation time and the
temperature of the Temperature page are used for every group. The groups of a
thermostat have to cover all atoms of the system, or GROMACS refuses the run.

ECCE writes the index file for the groups from the starting structure when
the task is launched, and sends it with the job. If you attach an index file
(`.ndx`) on the Inputs page, it is used as it is: the names of its groups are
the ones you write in the choices, and ECCE writes no index file. A residue
name that is not in the structure stops the launch, and the message lists
the names that are.

## Ensemble

On the Run control page, **Ensemble** chooses what the run keeps
constant:

- **NVE:** number of atoms, volume and energy. No thermostat and no barostat.
- **NVT:** number of atoms, volume and temperature. The thermostat holds the
  temperature; the temperature and the thermostat time are beside it.
- **NPT:** number of atoms, pressure and temperature. The thermostat and the
  barostat hold them and the box changes size; the pressure, the barostat
  time and the compressibility (in 1/bar) are beside it.
  Left at its default, the compressibility is water's (4.5e-5 /bar), or
  2e-6 /bar when molecules cross the cell (a mineral): a mineral stack is
  much stiffer than water, and water's value makes the box swing until the
  run fails. The value sets how fast the box relaxes, not its final size.

NPT keeps the thermostat on, since pressure coupling without temperature
coupling is not a useful ensemble. A calculation made earlier opens with the
ensemble its settings amount to.

The usual sequence for a solvated system is: minimise; NVT with position
restraints on the solute, to bring it to the temperature; NPT with position
restraints, to bring the density to equilibrium; then production, usually
NPT without restraints.

## Pressure coupling

On an Equilibrate or Dynamics task with constant pressure on (Pressure tab),
choose:

- **Barostat:** C-rescale (the default), Berendsen or Parrinello-Rahman.
- **Coupling type:** isotropic (the default), semiisotropic or anisotropic.
  The pressure and the compressibility of the Pressure tab are repeated for
  each direction the type has: `P P` for semiisotropic, and `P P P 0 0 0` for
  anisotropic, where the last three are the off-diagonal terms.
- **Coupling interval (steps):** how often the pressure is coupled. Leave it
  blank for GROMACS's own choice.

GROMACS 2025 does not take C-rescale with anisotropic coupling; the page says
so and leaves the choice to you. It takes Berendsen, but warns that the
barostat does not give a correct ensemble; ECCE lets that warning pass, so
use Berendsen for equilibration only.

## Settings that follow the force field

A force field was fitted with certain cut-offs. With others, the density, the
structure and the binding can come out differently. When **Prepare** has built
a protein system or a box of molecules, the Optimize, Equilibrate and Dynamics
tasks take these settings over when you open them, and the message area says so:

| Force field | What ECCE sets | Why |
|---|---|---|
| GROMOS (43a1 to 54a8) | cut-offs 1.4 nm; all bonds held fixed in Equilibrate and Dynamics | fitted or tested with an outer cut-off of 1.4 nm and all bond lengths fixed |
| CHARMM36 | cut-offs 1.2 nm; the van der Waals force switched off from 1.0 nm; no dispersion correction; bonds with hydrogen held fixed in Equilibrate and Dynamics | the GROMACS manual gives these settings |
| AMBER, OPLS-AA, CHARMM27 | nothing: cut-offs stay 0.9 nm, bonds with hydrogen held fixed | the published values lie between 0.8 and 1.2 nm |

You can change every value; ECCE then leaves your settings alone. The cut-off
is on the **Interaction** tab, the bonds are on **Constraints**, and the switch
is under **Extra .mdp lines**. Calculations you already have keep their values.

GROMOS was made with a reaction field beyond the cut-off, and with a list that
was updated less often for the far pairs, which GROMACS no longer has. ECCE uses
PME unless you choose the reaction field on the Interaction tab.

**Verify** and Launch tell you when a GROMOS or CHARMM36 run has a van der Waals
cut-off that is more than 0.05 nm from the value in the table, or CHARMM36
without its switch. You can run it anyway. A cut-off of 1.4 nm needs a box
more than 2.8 nm wide.

The papers behind the values are named in
`scripts/parsers/gmx_force_fields.ini` in the ECCE folder.

## Constraints

**Bonds held at fixed length** on the Constraints tab has three choices:

- **None**: every bond vibrates. Use a time step of 1 fs or less.
- **Bonds with hydrogen (h-bonds)**: the usual choice, for 2 fs.
- **All bonds (all-bonds)**: for GROMOS.

Water stays rigid in all three, unless you ask for flexible water. If you
write a `constraints` line under **Extra .mdp lines**, that line counts: the
field then shows its value and cannot be changed until you remove the line.

## Extra .mdp lines

Anything else goes in the last box, one `key = value` per line, for example
`DispCorr = EnerPres`, `fourierspacing = 0.16`, `verlet-buffer-tolerance =
0.005`, `rlist = 1.0` or `nstxout = 0`. The lines are written at the end of
the `.mdp`. A key you write replaces the line ECCE would write for it, with
`-` and `_` and capital letters taken as the same, so there is never a second
line for one key.

## Leave trajectory files on the machine

A run leaves `ener.edr` (the energies), `topol.tpr` (the run input grompp
built) and, for a Dynamics task that writes a trajectory, `traj.xtc` in the
run directory, and ECCE fetches them back when the job ends, with the
resolved topology `ecce_pp.top` and, when velocities are saved, `traj.trr`.
The **MD Analysis** panel works on these files (see [MD Analysis](md-analysis.md)). Tick **Leave
trajectory files on the machine** to keep all three there instead. Files
larger than the fetch limit (500 MB each, unless the site sets another) are
left there in any case, with a note in the job output; fetch them later with
`ecce-fetch`.

## Save velocities

Tick **Save velocities every ... steps (for speed distributions)** and give the
interval to write `nstvout`: the velocities go to `traj.trr`, which ECCE
fetches with the other files (under the same size limit) and which the
**Speed Distribution** panel needs. It is off by default, since a `.trr` is
large. An `nstvout` line under Extra .mdp lines takes precedence.

## Continuing a run

A Dynamics task that follows another Dynamics task continues its clock: the
new `.mdp`'s `tinit` is the time at which the previous run ended,
unless you set a **start time** on the Run control page. The start of a
temperature change counts from the start of the run itself. An initial time of 0
means the same as leaving it blank — continue from the previous task — so set
a non-zero time when a run should restart its own clock.

A run made with an older version may start at twice the time at which the run
before it ended (its `.mdp` has both `tinit` and `init-step`): only its times
are too late, its energies, structures and averages are right.

A pull run is different, because GROMACS moves the spring with the clock. A new
pull starts at 0 ps, with the spring at the present distance. A pull that
follows the same pull (same groups, direction and rate, velocities continued)
keeps the clock and the position of the spring. ECCE reads that position from
the results of the first pull, so run the first pull before you set up the
second. **Verify** warns when the spring starts more than 0.05 nm away from the
present distance.

## Checking the run: Verify

**Verify...**, beside **Launch...**, checks the settings on screen, saved or
not. Your computer does not need GROMACS for it. It looks at:

- the settings against each other: cutoffs, coupling times, one value for each
  group or direction, the time step for bonds to hydrogen;
- the cutoff against half the box, and the distance of a pull at its end
  against half the box;
- groups that are not in the structure or the index file;
- include files that the topology names and nobody attached;
- the atoms and the net charge of the topology against the structure;
- a run that continues an earlier one, but starts without velocities;
- compressibility and **Periodic molecules** for the kind of system.

Each problem is one sentence that says what to change. The last line says
where GROMACS's own check (`grompp`) runs: on this computer when GROMACS is
here, otherwise on the compute machine, before the job is submitted. In
GROMACS Prepare the same button checks the structure against the box and shows
what will run.

**Also check with GROMACS on** *machine* asks GROMACS itself, on a computer where
it is set up; choose the computer beside the button. ECCE copies the inputs to a
temporary folder there, runs `grompp` (for a protein Prepare, `pdb2gmx`) and
removes the folder. No job starts. The answer appears below the other checks, and
names the setting where ECCE knows it. You can go on reading meanwhile, or click
**Cancel check**. ECCE uses the login that is open or the stored password and does
not ask for one; if the machine refuses, log in to it from Launch first.

**Launch...** makes the same checks and asks if it should go on. You can
always launch anyway.

## Running on GPUs

A GROMACS task runs on GPUs when the Launcher's **GPUs:** field is above 0.
The field appears for queues that have GPUs in Register Machines (Queues
tab, **GPUs**). The job script requests the GPUs from the queue manager and
runs mdrun as one rank on one node and one GPU, with every processor as an
OpenMP thread of that rank (`--ntasks=1 --cpus-per-task=<processors>` on
Slurm). The non-bonded work goes to the GPU; PME and bonded work too for
`integrator = md` (`-nb gpu -pme gpu -bonded gpu`), while energy
minimisation (`steep`) and the other integrators leave PME and bonded to
mdrun (`-pme auto -bonded auto`), since GPU PME supports only dynamics. More
than one GPU, or more than one node, is reduced to one, with a note in the
job script and a warning at launch.
It does not add `-update gpu`: GROMACS refuses or misbehaves with GPU update
together with the pull code or `constraints = all-bonds`, which pulling and
umbrella runs use. Use the GROMACS **GPU program** or **GPU modules** of the
machine (Register Machines, Codes tab) for the GPU build; without them the
CPU program is used, and ECCE warns at launch when that does not look like a
GPU (CUDA) build. On Kebnekaise, for example, set the queue's GPU types to
`v100 a40 a6000 a100 l40s h100 mi100` with a max of 8, and the GPU modules to
`GCC/13.2.0 OpenMPI/4.1.6 GROMACS/2024.3-CUDA-12.4.0`; one H100 with 24
processors is then `#SBATCH --gpus=h100:1` and, for an MD run, `gmx mdrun
-ntmpi 1 -ntomp 24 -nb gpu -pme gpu -bonded gpu`.
