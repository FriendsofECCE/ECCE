# CP2K: a reaction path with the nudged elastic band

The run types **Transition State (NEB)** and **Transition State (NEB-CI)**
find the minimum-energy path between two structures. NEB-CI makes the
highest image climb to the saddle point, so its top is the transition state.
If the highest point is one of the two ends, no barrier was found and the
calculation has no TS energy.

1. Make a calculation for the reactant and one for the product. Both need the
   same atoms in the same order and the same cell.
2. In a new calculation of the reactant, choose the run type NEB or NEB-CI.
3. In the **Calculation Editor**, pick the product (and, if you have one, a
   guess for a structure in between). The editor matches the atoms and warns
   if they do not fit. The product is not rotated or shifted in the cell; an
   atom that crosses the cell boundary is replaced by its nearest periodic image.
4. In **Runtype Details** set:
   - **Images between the ends**: how many structures CP2K puts between the
     two ends. The ends are extra, so 5 gives 7 points on the path.
   - **Spring constant** in Ha/bohr^2: how strongly neighbouring images are
     held together. The default 0.02 suits most cases.
   - **Re-optimise the end points at this level**: Automatic re-optimises them
     only if they came from another level of theory.
   - **Maximum Steps** of the band optimisation.

When the job has finished, the energy of every image and its structure are in
the **IRC Path** panel, one point per image, both ends included. A band
that has not converged in the given steps is shown as it stands.
