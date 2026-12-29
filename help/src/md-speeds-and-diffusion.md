# Speeds and diffusion in a molecular dynamics run

Two panels of the Builder analyse the motion of the atoms in a GROMACS dynamics
run: **Speed Distribution** and **Displacement (MSD)**. Open them from the
**Properties** list, in the Energies group beside **Pull Force**. They appear for
every GROMACS dynamics run that saves a compressed trajectory (.xtc): after
mdrun the job runs ECCE's `mdanalysis` program on the trajectory and topology.
The displacements need only the trajectory; the speeds need velocities, which
GROMACS saves only with `nstvout` (tick **Save velocities every ... steps** on
the Run page, or write `nstvout = 50` under Extra .mdp lines). Without them the Speed Distribution panel says that no velocities were
saved. A machine without ECCE installed skips the analysis and says so in the
job's log. An imported GROMACS run gets the same analysis when its folder holds
the .xtc, the topology and the .mdp (with `gmx` installed, the topology is read
through `gmx grompp`, so library force fields are found); an `ecce-parse-md.txt`
in the folder (below) is used as it is. The examples of the **General
Chemistry** set (see [Example calculations](example-calculations.md)) carry the
analysis already.

## Speed distribution

The panel draws a histogram of the speeds of the atoms, averaged over every
frame of the trajectory, for each kind of atom in the run (atoms of equal mass
are one kind); the plot takes at least half of the panel, and the legend has one
entry per gas. The dashed curve of the same colour is the Maxwell-Boltzmann
distribution,

f(v) = 4π (m / 2πk<sub>B</sub>T)<sup>3/2</sup> v² exp(−mv² / 2k<sub>B</sub>T),

for the run's reference temperature T (the `ref-t` of its parameter file) and
the atom mass m from its topology. Three short ticks on the speed axis, in the gas's colour, mark the speeds of that
curve (hold the pointer over one for its name): the most probable speed (√(2k<sub>B</sub>T/m)), the mean speed
(√(8k<sub>B</sub>T/πm)) and the root-mean-square speed (√(3k<sub>B</sub>T/m)).
The table above the plot gives, for each gas, the measured mean and rms speeds
with the Maxwell-Boltzmann value in brackets, and the most probable speed. The
speed axis ends where the curves have fallen to 2 % of the tallest peak; the
tail is still in the data and in the exported .csv.

The speeds need the velocities of the run, saved with `nstvout`; a run without
them has no speed distribution. **Compare...** draws selected calculations of the
same folder over this one: helium over argon shows that the lighter atoms are
faster by √(m<sub>Ar</sub>/m<sub>He</sub>), and the curve is lower and wider. The
ECCE-MD runs argon_gas_120K, argon_gas (300 K) and argon_gas_1000K are one box at
three temperatures: as T rises the peak moves to higher speeds and the curve
broadens, and the mean speed grows as √T (252, 399 and 728 m/s). Each
run is named by its study (for a GROMACS run) or calculation, as in
"Ar (ar-gas-300K)" in the legend once runs are compared; the tick names
also give the temperature ("rms Ar 300 K"). **Remove**
takes all compared runs off again; **Export .csv...** writes the histograms and the curves.

## Displacement

The panel draws the mean-square displacement (MSD) of each molecule type against
the lag time. A molecule is represented by its centre of mass, followed through
the periodic box without jumps, and the displacement over a lag time is
averaged over all molecules and over the time origins along the trajectory.

At short times the atoms of a dilute gas fly freely and the MSD grows as t²; once
collisions have randomised the direction it grows linearly. The **Log-log**
check box shows both: a slope of 2 for the free flight, a slope of 1 for
diffusion. In the linear part the Einstein relation gives the diffusion
coefficient,

D = slope / 6.

The dashed line is the straight line fitted to the points between the two
vertical lines. **Fit from ... to ... ps** sets that range (the default is the
last three quarters of the lag times; the longest lag times have the fewest
independent origins, so pick the range where the curve is straight); **Fit**
applies it. D is given in 10⁻⁵ cm²/s and in m²/s. **Compare...** draws selected
calculations of the folder over this one: liquid argon over argon gas, or decane
over water, with each curve fitted on its own.

## Compare calculations

In either panel, **Compare...** lets you tick up to eight other calculations; reopening it shows the current selection, and OK replaces that set (untick all to clear it). If more than eight are ticked, the first eight in folder order are used; each run has its own colour and a calculation-name suffix in the legend and CSV, and **Remove** clears them all.

## Making the analysis for your own run

The program `ecce-mdanalysis` reads the topology and the `.trr` or `.xtc` file of
a run and writes the file that ECCE imports:

    ecce-mdanalysis --top topol.top --mdp prod.mdp \
        --traj prod.xtc --out ecce-parse-md.txt

Add `--vel prod.trr` for the speed distribution. `--fit-from` and `--fit-to` set
the fit range of the summary it prints; `--lags` sets the number of lag times.
Put `ecce-parse-md.txt` in the folder of the task you import (see
[Importing a calculation](importing-a-calculation.md)). Positions written every
1 ps or more often suit the MSD.

**A gas needs frames written often.** From frame to frame each molecule is followed
by its shortest step through the periodic box, so one that moves half the box edge
or more is lost and *D* comes out too small; a note under the plot, and a warning on
the command line, say so. Write a frame at least every *L*/(10 *v*), with *L* the box
edge and *v* the rms speed: every 1 ps for neon at 300 K (0.6 nm/ps) in a box of
80 Å. Runs of ECCE-MD store the path itself, as LAMMPS runs made by ECCE do, and do
not need this.

Radial distribution functions, energy terms and the other GROMACS analyses
are on the **MD Analysis** panel: see [MD Analysis](md-analysis.md).
