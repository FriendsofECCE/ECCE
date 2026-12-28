# A GROMACS calculation from your own files

A GROMACS study (see [Your first GROMACS calculation](gromacs-first-calculation.md))
builds its inputs for you. If you already have a run set up, with your own
`.mdp`, structure and topology, make it as one GROMACS calculation instead.
It is a calculation like an ORCA or xTB one: it can be rerun, continued from
its final frame, and its structure can go to and come from other codes.

## Inside a study instead

To start a study from your own files, select the study and choose
**File > Import Files into Study...**. Pick the task (Minimisation,
Equilibrate or Dynamics) and the `.mdp`, `.gro` and `.top` files. They become
that task, Ready to launch after the task before it. A ready `.tpr` is not
accepted there.

## Make the calculation

1. Select a project in the Organizer.
2. Choose **File > New > GROMACS Calculation from Files...**.
3. Choose the run input: a `.mdp` file, or a `.tpr` file that is ready to run.
4. For a `.mdp`, ECCE then asks for the starting structure (`.gro`) and the
   topology (`.top`). Each dialog opens in the folder of the file before it.

ECCE stores the files with the calculation. The `.mdp` is kept exactly as you
wrote it. The files your topology includes (`#include` lines, including a
force-field folder such as `min.ff/`) are attached when they lie beside the
topology, and so is an index file (`.ndx`) in the topology's folder. The
message line lists any include it could not find; GROMACS's own library
files are not stored, and grompp reads them on the machine that runs the job.

The calculation is named after the `.mdp` (or `.tpr`) file, with a number
added if the name is taken, and it is Ready to launch.

A structure in `.pdb` format is not accepted. Convert it first:

```
gmx editconf -f structure.pdb -o structure.gro
```

## Run it

Before the job is submitted, ECCE tries the input with `gmx grompp`: on your computer
if GROMACS is installed there, otherwise on the machine the job goes to. If the job
would stop, the Launcher shows the message of grompp and you choose **Cancel** or
**Launch anyway**. If the input cannot be tried within 30 seconds, or `gmx` is not
found there, the Launcher says that it was not checked and submits the job.

Launch it as any calculation. The job runs `gmx grompp` and then `gmx mdrun`;
with a `.tpr` there is no grompp step, and the `.mdp` (if you gave one) is
only stored for reference. The energies, the trajectory and the final
structure are stored and shown as for a study.

There is no editor for this calculation: your `.mdp` is the setup. Change the
run by making a new calculation from the changed file.

## Make more calculations from it

Right-click the calculation and use:

- **Duplicate**: a copy with the same files, Ready to launch.
- **Duplicate with Final Geometry** (also **Edit > New from This > Duplicate with
  Final Geometry**): a copy whose starting `.gro` is the final frame of the run,
  velocities included. A calculation made from a `.tpr` has no `.gro`, so its
  copy runs the same `.tpr` again.
- **New Calculations in Another Code...** (select the calculation and one more,
  or use **Tools > New Calculations in Another Code...**): a calculation in
  another code, for example xTB or ORCA, that starts from the final frame.

The other way, from an xTB, ORCA or other calculation to GROMACS: select the
calculation, choose **Tools > New Calculations in Another Code...** and pick
**GROMACS (from files)**. ECCE asks for your `.mdp`, `.gro` and `.top` as
above, and the coordinates in the `.gro` are replaced by the calculation's
final structure. The atoms must be the same and in the same order as in the
`.gro`; if they are not, the calculation is not made and the message line
says which atom differs. The `.gro`'s box line is kept and its velocities are
dropped.

## Make a Martini 3 membrane

The easy way is a **GROMACS MD Prepare** task with the source *Coarse-grained
(Martini 3)*: see [Preparing a protein for GROMACS](gromacs-prepare.md). The
program behind it also runs in a terminal and writes the `.mdp` files:

```
python3 $ECCE_HOME/data/client/packs/MARTINI/parsers/martini_bilayer.py \
    --lipids POPC:64 --temperature 303 --out membrane
```

`$ECCE_HOME` is the folder ECCE is installed in. `POPC:64` means 64 POPC lipids
in each half of the membrane. Mix lipids with a comma: `POPC:45,CHOL:19`.
`--list` shows the lipids there are, and `--help` the other choices (water, salt,
two different halves). With `--random` the lipids and the water start at random in a
cube and assemble themselves; the steps are then `minimise`, `settle`, `assemble`
and `relax`.

The folder `membrane` then holds the structure (`conf.gro`), the topology
(`topol.top`), the index file and one `.mdp` for each step. Make a calculation
from them as above: first `minimise.mdp`, then each next step from the final
structure of the one before. Or type `sh run.sh` in the folder to run all steps
without ECCE. Keep the settings in the `.mdp` files: Martini 3 is made for them,
and the usual ones for atoms give wrong results.

Choose a temperature at which the lipid is fluid. DPPC needs about 323 K.

After the run, this gives the area per lipid and the thickness, without the
first 10 ns:

```
python3 $ECCE_HOME/data/client/packs/MARTINI/parsers/martini_membrane.py \
    --dir membrane --begin 10000
```

A membrane needs time to find its area: use runs of 30 ns or more.

Cite for the force field P. C. T. Souza and others, Nature Methods 2021,
doi:10.1038/s41592-021-01098-3, and for the lipids K. B. Pedersen and others,
ACS Central Science 2025, doi:10.1021/acscentsci.5c00755.

## A Martini run is shown as beads

If every particle in the topology is a Martini bead, the Viewer draws spheres,
not atoms. The sphere size follows the bead type: regular beads (for example
`W`, `SN4a`, `C1`) are about 4.7 Å across, small ones (`S...`) about
4.1 and tiny ones (`T...`) about 3.4. Water is light blue, choline blue,
phosphate orange, polar beads green or red, tails grey. The structure in the
Viewer is the one written at launch; after the run it takes the last frame.

Water that would cover the rest starts hidden: when more than half of the beads
are water, and not all of them. A line in the message panel says so.
**Options > Show Water** shows and hides the water, for atoms as well as beads.
It changes the picture only, also while Geometry Trace plays: saving, counting
and analysis keep the water.
