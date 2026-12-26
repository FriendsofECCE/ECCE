# Quantum ESPRESSO: a reaction path with the nudged elastic band

The run types **Transition State (NEB)** and **Transition State (NEB-CI)**
calculate the minimum-energy path between two structures in the same unit cell,
for example the hop of an atom between two sites of a crystal. A row of
structures, called images, is placed between the two ends and optimised
together. In NEB-CI the image of highest energy climbs to the saddle point, so
its energy gives the barrier directly.

The calculation is run by `neb.x`, which is installed beside `pw.x`. No other
registration is needed.

1. Optimise the reactant and the product in two calculations. Both need the
   same atoms and the same unit cell. Do not optimise the cell of only one of
   them.
2. Make a new calculation from the reactant and choose the run type NEB or
   NEB-CI.
3. In the **Calculation Editor**, pick the product. A guess for a structure in
   between is optional.
4. In **Runtype Details**, set:
   - **Images between the ends**: the number of structures between the two
     ends. The ends are added, so 5 gives 7 points on the path.
   - **Path Threshold** in eV/Å: the optimisation stops when the force on every
     image, perpendicular to the path, is below this value.
   - **Largest** and **Smallest spring constant** in Ha/bohr²: the strength of
     the springs between neighbouring images. With a larger value for the
     largest constant, the images lie closer together near the saddle point.
   - **Re-optimise the end points at this level**: Automatic optimises the ends
     only if they were calculated at another level of theory.
   - **Maximum Steps** of the path optimisation.

When the job has finished, the energy and the structure of every image are in
the **IRC Path** panel. The input checker compares the atoms of the images and
checks the settings of the path.

## How the two ends are matched

- The positions in the cell are kept. The product is neither rotated nor
  shifted onto the reactant, because the atoms would leave their sites in the
  crystal.
- An atom that crosses the cell boundary is replaced by its nearest periodic
  image, so that the path is the shortest one.
- If most atoms are displaced in the same direction, the editor shows a
  warning. The displacement becomes part of the path. Unless it is intended,
  give both ends the same origin.
- If the two cells differ, no input is written.

## Computing time

Every image needs a full SCF calculation in every step. A path with 5 images
and 30 steps costs about 150 SCF calculations.
