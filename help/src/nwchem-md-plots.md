# NWChem MD Plots

The **NWChem MD Plots** panel draws the files NWChem writes during a molecular
dynamics run. Use it to see whether a run has settled, and what a potential of
mean force (PMF) run has sampled. Open it from the **Properties** list, in the
Energies group. It is listed when the calculation has such files.

**Plot** chooses what is drawn:

- **Properties of the run** (`.prp` file): any property against any other, for
  instance temperature, pressure, density or an energy against time. Choose one
  property for the X axis and one or more for the Y axis. **Filter** shortens a
  list to the names that contain the text. Either axis can have a logarithmic
  scale, and the curves can be points, lines or both.
- **PMF: energy against coordinate** (`.pmf` files): one point for each recorded
  step.
- **PMF: distribution of the coordinate** and **of the energy**: how often each
  value occurs, in 20 bins. Neighbouring windows of a PMF need overlapping
  distributions of the coordinate.

**Energy unit** chooses kJ/mol, kcal/mol or Hartree for the energies in the plots
and the exported table; it is the same setting as in the other energy plots.

For the PMF plots, choose the **PMF directive** (the number of the restraint in
the input) and the **frames**. The frames share one plot, or each gets its own
with **One plot for each frame**.

The units are on the axes. The `.pmf` file does not say what its coordinate is:
a distance is in nm, an angle in radians.

**Export .csv...** writes the plotted numbers and **Save Picture...** a PNG file.
The box at the bottom says how many frames were read and what was left out.
