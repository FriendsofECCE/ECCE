**ECCE 9.8.0-beta.1** is a test version. Please try it and report problems as [issues](https://github.com/FriendsofECCE/ECCE/issues). For work that matters, and for teaching, use [the latest release](https://github.com/FriendsofECCE/ECCE/releases/latest). Your calculations from 9.7 open in it; keep a copy of them all the same.

**Platforms.** Linux (Debian 13; the Ubuntu, RHEL/Rocky and Fedora packages are built on those systems but not tested). Windows 10 and 11. macOS, Apple silicon and Intel: experimental.

## The three big changes

- **Every code is a pack.** Under **Edit > Preferences > Codes** you choose which codes ECCE shows. A new installation offers ECCE's own three, and any other code once it is registered on a machine. A code can be added or updated without a new ECCE.
- **Two more programs come with ECCE** and need no installation: **ECCE-MD** for molecular dynamics and **ECCE-PW** for crystals. Both are made for teaching: small systems, a few minutes on a laptop. Class examples for both are in **General Chemistry**.
- **LAMMPS** can be set up, run and analysed: molecules and proteins, minerals, metals, reactive force fields with bonds that break and form, coarse-grained Martini 3 models, stages with restraints, stretching and shear, elastic constants, viscosity and thermal conductivity. Energies were checked against GROMACS, elastic constants and conductivity against published values.

## Results that were wrong before: please read

- **Held distances, angles and dihedrals in Gaussian** (Geometry Constraints) were set but not held: Gaussian optimised them freely, and nothing said so. All versions up to 9.7.1. Repeat such runs. Scans were right. NWChem let go too when symmetry was on, without AutoZ, or with Stepper (#1514).
- **GROMACS pull runs** started with the spring already ahead by the pull rate times the length of the equilibration. The force curve was distorted. Repeat such runs; umbrella windows themselves have no moving spring (#1501).
- **MINFF with OPC water** used a wrong geometry for the rigid water molecule. Repeat such runs (#1497).
- **Entropy after an optimisation with frequencies** used the starting structure for the rotation. The error is small, below 1 J/(mol K) in our tests.
- **A new workflow step** did not take over functional and basis set, and calculated with the simplest method without saying so. It now keeps the method, and says what it takes over (#1499).
- **Double bonds from a SMILES string** could be twisted, in rings above all, because Clean treated the atoms as saturated (#1498).
- **Densities of open-shell molecules** could leave out shells that hold only beta electrons.

## Also new

**Building**
- Structures from the Protein Data Bank and the Crystallography Open Database: **Add Structure > From a Database**.
- Replace a group by a fragment from the Structure Library or from another calculation.
- Polymer chains and crystals, disordered crystals, lattice planes, solvent shells, ligands round an ion.
- The Structure Library was checked against PubChem and 30 molecules corrected. It also finds short names such as acac or bipy.

**Orbitals, density and spectra**
- ECCE-QM lines up orbitals of equal energy with the symmetry axes, so that the pictures look as they do in a textbook (#1495).
- Bond orders, also drawn on the bonds. Deformation density, Fukui functions, electron clouds, molecular surface.
- ECCE-QM: excited states, range-separated functionals, effective core potentials for heavier elements.
- ECD and VCD spectra from ORCA and Gaussian 16. Up to six spectra in one plot.

**Reactions and workflows**
- Reaction paths over several steps, NEB with ORCA and CP2K, rigid scans.
- GROMACS and LAMMPS as workflow steps; a cluster from an MD run goes to a quantum code.

**Crystals**
- Band structures and density of states with Quantum ESPRESSO. Powder patterns with peak shape and preferred orientation.
- The cell, its volume and the pressure for each step.

**Molecular dynamics**
- **Verify** checks the settings in every GROMACS editor, also when GROMACS is not on your own computer.
- Umbrella sampling says which windows are still moving, and can leave out the beginning of each.
- A running simulation can be watched while it runs.

**Everywhere**
- One energy unit for all plot panels.
- Large structures open two to three times faster; trajectories play up to ten times faster.
- The Machine Browser's check mark now means that a login has worked.

## Known issues of the beta

- Submitting many jobs to a cluster is slow, about 25 seconds each (#1504).
- On a small screen (1366 x 768) several plots in the side column are too low to read; make the panel or the window larger (#1225).
- GROMACS starts with cut-offs of 0.9 nm for every force field. GROMOS needs 1.4 nm: set it on the **Interactions** tab of each step (#1507).
- A pair list update interval typed on the **Interactions** tab of a GROMACS step is not used; the run takes 10 steps (#1206).
- GROMACS Prepare can't use a protein with capped ends (ACE, NME) (#1508).
- Martini 3 membranes can be run from your own files, but not yet built in ECCE. A system with salt is shown as atoms, not beads (#1205).
- LAMMPS with a MACE model is written but was never run.
- Not yet tried: a central server with packs, and most codes as packs on Windows and macOS.
