# Notes for the lab instructions (from the 2026-12 run-through on Kebnekaise)

What the full run-through of the three QM exercises (Gaussian 16) and the MD lab
showed. Each point is something a student will meet; the instructions should say
it before they do.

## QM exercises (Gaussian 16, B3LYP-D3(BJ)/6-31G*)

- **Gaussian program path.** The machine's Gaussian entry must name the program
  as `g16` (from the module), not an absolute path: the absolute path is missing
  on some compute nodes and the job fails at start.
- **NBO charges come from Gaussian.** Gaussian's built-in NBO 3.1 needs nothing
  else on the cluster. (ORCA would need a separate NBO install, which the cluster
  does not have, so the lab uses Gaussian throughout.)
- **Reading the route line.** Gaussian wraps a long route section over several
  lines in the output, so a keyword such as `empiricaldispersion=GD3BJ` or
  `Pop=NBO` can sit on the second line. Tell students to read the whole block.

### Exercise 1 (Diels-Alder)

- **Planar s-cis butadiene is not a minimum.** Optimised as planar it has one
  imaginary frequency (about -127 cm^-1): it is the saddle point between the two
  gauche forms. Either say so and use it as an example of reading frequencies, or
  let students displace it and find the gauche minimum.
- **The reactant complex is a very flat surface.** Optimised from the shipped
  start it ended with two small imaginary frequencies (about -108 and -32 cm^-1).
  The fix is to displace along those modes and optimise again. Tell students to
  check the frequencies of every optimised minimum and what to do if one is
  imaginary.
- **Cyclohexene can end up as a boat.** From a poor start the optimisation found
  a boat-like ring with a lowest frequency of 10 cm^-1, 5.7 kcal/mol above the
  half-chair. Start from a half-chair;
  check that the C=C bond is about 1.34 A and the ring is a half-chair.
- **Transition state.** QST3 from reactant complex, product and a TS guess gives
  a TS with exactly one imaginary frequency (about -510 cm^-1). Students should
  check for exactly one and look at its motion (the two forming C-C bonds).
- **IRC.** With Gaussian's default IRC settings (both directions, step 0.10) the
  run stopped on the product side with "Maximum number of corrector steps
  exceded", and the reverse direction then never ran, because the error ends the
  whole job. What worked: step size 5 (0.05 bohr amu^1/2) with 40 points per
  direction, and the reverse direction as a separate calculation (Direction:
  Reverse). Simplest for students: two IRC calculations, Forward and Reverse,
  each with step size 5 and 40 points.
- **Numbers to expect** (B3LYP-D3(BJ)/6-31G*, electronic energies, true minima
  for complex and product): reaction energy (complex to cyclohexene) about
  -49 kcal/mol, barrier from the complex about 16 kcal/mol. The boat product
  lies 5.7 kcal/mol above the half-chair, so a wrong product conformer shifts the
  reaction energy by that much; the complex's imaginary modes cost only
  0.5 kcal/mol.

### Exercise 2 (hydrogen bond)

- Phenol, water and the phenol-water complex all optimise to minima. Binding
  energy about -11 kcal/mol (no counterpoise correction).

### Exercise 3 (Raman)

- Gaussian's DFT frequencies do not give Raman activities by default; the
  calculation must ask for Raman (ECCE does this when Raman is ticked). Check
  that the activities are in the output before plotting.

## MD lab (GROMACS, 2BEG umbrella sampling)

- **The pull stops before it ends.** With the lab's settings (box 12 nm in z,
  pull rate 0.01 nm/ps, k 1000, 500 ps), chain A moves ahead of the spring and
  reaches 0.49 times the box length (5.94 nm) at about 430 ps. GROMACS then stops
  with "Distance between pull groups ... is larger than 0.49 times the box size".
  The trajectory up to that point is enough for windows up to 5 nm. For the
  instructions: either pull for 400 ps instead of 500, or make the box 13 nm in
  z. **Not yet decided.**
- **Windows.** 23 windows from 0.46 to 4.86 nm, 0.2 nm apart, taken from the pull
  trajectory; each frame lies within 0.07 nm of its target distance. Each window
  is an equilibration followed by a production run (2 ns here, to save cluster
  time; the lab has 10 ns).
- **Equilibration check.** NPT gave 310 K and about 966 kg/m^3; worth asking
  students to check both before pulling.
- **GPUs.** ECCE asks Slurm for GPUs (Launcher GPUs field). On an A100 a 2 ns
  window takes about 4 minutes (790 ns/day) with 8 cores, as fast as with 24;
  on 28 CPU cores it takes about 35 minutes (90 ns/day). On the H100 nodes
  GROMACS 2024.3 (CUDA 12.4) did not detect the GPU (driver CUDA 13.0): use
  A100 nodes until that is sorted out.
- **Result (2 ns windows, 39 windows, WHAM at 310 K).** The PMF falls from a
  plateau at large distance to its minimum at 0.48 nm; binding free energy
  about 117 kJ/mol (28 kcal/mol). With only the first 23 windows WHAM showed
  14 gaps and a spurious 70-80 kJ/mol barrier near 1 nm: students will see the
  same and should be told that a barrier next to a gap is not real.
- **WHAM temperature.** Run `gmx wham` with `-temp 310`: the course's
  data_analysis.sh leaves it at the default 298 K.
- **Gaps that cannot be filled from the pull.** Near 0.82 and 1.12 nm the pull
  jumped between saved frames, so no frame lies in the gap and a new window
  lands next to an old one. Saving pull frames more often (the course writes a
  frame every 10 ps = 0.1 nm of pull) avoids this.
