# MLP (MACE): energies, geometries, vibrations and dynamics with a machine-learned potential

The **MLP (MACE)** code calculates energies, optimised structures, unit cells,
molecular dynamics and vibrations of molecules and crystals with the MACE
potentials [1]. The potentials MACE-MP-0 [2] and their successors were trained
on a large set of density functional calculations of crystals. A calculation
gives the energy, the forces and, for a crystal, the stress in seconds to
minutes, where a density functional calculation takes hours. Typical
applications are the comparison of many candidate structures, such as ion
positions in a large oxide cell, before the best ones are calculated with CP2K
or Quantum ESPRESSO, and starting structures for such calculations.

One of two programs evaluates the potential, and **Program** in **Theory
Details** selects it:

| | ECCE-ML (included) | Python environment |
|---|---|---|
| Installation | none; the model file is downloaded once | PyTorch, `mace-torch` and ASE, about 1.5 GB |
| Runs on | Linux, macOS and Windows | Linux and macOS |
| Processor | CPU | CPU or NVIDIA GPU |
| D3 dispersion | yes | yes, with `torch-dftd` |

The optimisation, the dynamics and the vibrations are the same in both cases.

MLP (MACE) is also a code in the workflow view (`workflows`): a geometry
arrow into an MLP step starts it from the previous step's final structure,
charge and multiplicity (and cell), and one out of it gives the next step the
relaxed structure with its cell.

**The energies are for screening, not for reporting.** They rank structures
that are alike. They are not DFT energies and are not a result to quote.

## ECCE-ML

ECCE-ML is a program that uses the MACE potentials [1]. It calculates energies,
optimised structures, unit cells, molecular dynamics and vibrations of molecules
and crystals. It is included in ECCE and is the default program of a new
calculation. On the computer that runs ECCE, **Machine:** `localhost`, it does
not have to be registered.

### The model file

ECCE-ML reads the published model file, which is downloaded once:

1. Open the page of the model and download the file.
2. Put the file into the folder `.cache/mace` in your home folder. Create the
   folder if it does not exist. On Windows it is
   `C:\Users\<name>\.cache\mace`.

| Model | File | Page |
|---|---|---|
| `medium-mpa-0` | `mace-mpa-0-medium.model` | [mace_mpa_0](https://github.com/ACEsuit/mace-mp/releases/tag/mace_mpa_0) |
| `medium-0b3` | `mace-mp-0b3-medium.model` | [mace_mp_0b3](https://github.com/ACEsuit/mace-mp/releases/tag/mace_mp_0b3) |
| `small` | `2023-12-10-mace-128-L0_energy_epoch-249.model` | [mace_mp_0](https://github.com/ACEsuit/mace-mp/releases/tag/mace_mp_0) |
| `medium` | `2023-12-03-mace-128-L1_epoch-199.model` | [mace_mp_0](https://github.com/ACEsuit/mace-mp/releases/tag/mace_mp_0) |
| `large` | `MACE_MPtrj_2022.9.model` | [mace_mp_0](https://github.com/ACEsuit/mace-mp/releases/tag/mace_mp_0) |
| `medium-omat-0` | `mace-omat-0-medium.model` | [mace_omat_0](https://github.com/ACEsuit/mace-mp/releases/tag/mace_omat_0) |
| `small-omat-0` | `mace-omat-0-small.model` | [mace_omat_0](https://github.com/ACEsuit/mace-mp/releases/tag/mace_omat_0) |
| `mace-matpes-pbe-0` | `MACE-matpes-pbe-omat-ft.model` | [mace_matpes_0](https://github.com/ACEsuit/mace-foundations/releases/tag/mace_matpes_0) |
| `mace-matpes-r2scan-0` | `MACE-matpes-r2scan-omat-ft.model` | [mace_matpes_0](https://github.com/ACEsuit/mace-foundations/releases/tag/mace_matpes_0) |

A model that the Python environment has downloaded into `~/.cache/mace` or
into `~/ecce-mlp` is found there. To use another folder, set the environment
variable `ECCE_ML_MODELS` to it. If the file is missing, the output names the
file, its page and the folders that were searched.

ECCE-ML compares the file with the published one (SHA-256) before the first
calculation. If a file under one of these names has other contents, Launch and
the Input Checker say so and the run stops: download it again. To use a model of your own, write its path into line 1 of the
input file, for example `model=/home/user/my.model`; a path contains a `/` and
no spaces. The output then says "own model file".

### An example: the unit cell of silicon

1. Build the cubic cell of silicon with eight atoms and *a* = 5.431 Å in the
   Builder and save it in an MLP (MACE) calculation.
2. In the Editor, choose **Runtype:** `Geometry`. In **Runtype Details...**,
   tick **Optimize the cell**. In **Theory Details...**, leave
   **Program:** at `ECCE-ML (included)` and the model at `medium-mpa-0`.
3. Click **Launch...**, leave **Machine:** at `localhost` and click **Launch**.

The optimisation converges after 7 steps with *a* = 5.466 Å and the total energy
−43.318 eV, and takes a few seconds. The model was trained on PBE data, and PBE
gives a longer cell axis than the experimental value of 5.431 Å.

### On another computer

ECCE-ML uses `bin/ecce-mlp-driver` of the ECCE installation on that computer.
Without an installation, copy the file `bin/ecce-mlp-driver` of an ECCE for the
same operating system to it, register the computer in **Register
Machines** and give the path in the file `~/.ECCE/CONFIG.<machine>` on the
computer that runs ECCE:

    ecce-mlp-driver: /home/you/bin/ecce-mlp-driver

The machine is then offered for MLP (MACE) calculations. The model file has to
be on that computer as well, in the folder named above.

### Graphics card

ECCE-ML computes on an NVIDIA graphics card through the graphics driver; the
CUDA toolkit is not needed. The program is built for cards of the Maxwell
generation (GeForce GTX 750, 2014) and later. It has been tested on a GeForce RTX 3050
under Linux only. Seconds for the energy and forces of magnesium oxide with
medium-mpa-0 in `float32`, on a computer with this card and four processor cores
(eight threads):

| Atoms | Graphics card | Processor |
|---|---|---|
| 64 | 0.0095 | 0.025 |
| 512 | 0.051 | 0.31 |
| 1728 | 0.17 | 0.84 |

A processor with about 20 cores is as fast as this card.

The card computes in single precision (`float32`). In tests against double
precision the energy differed by less than 2·10⁻⁷ eV per atom, the forces by less
than 10⁻⁵ eV/Å and the frequencies of water, ethanol and magnesium oxide by at
most 0.02 cm⁻¹. An optimisation with a force threshold below 2·10⁻⁴ eV/Å ends
with steps in double precision on the processor. D3 dispersion is always computed
on the processor.

When there is no card, when its memory is too small or when it fails during the
run, the output says so in one sentence and the processor computes. The output
states the place in the line `Computed on:` and the time per structure at the end.
Models with more than 128 channels, or with a number of channels that is not a
multiple of 8, run on the processor.

### Capabilities and limits

- On the processor, ECCE-ML uses the number of cores given in the Launch window.
- The Python environment has its own setting for an NVIDIA GPU (CUDA).
- The potential contains the elements of its training set. An element that the
  model does not contain stops the calculation with a message.
- Charge and spin are not part of the model.

In a terminal, `ecce-ml MODEL FILE.xyz` prints the energy, the forces and the
stress of one structure; `ecce-ml` without arguments lists the options.

## Setting up the Python environment

The Python environment is needed only for **Program:** `Python environment`.
ECCE does not contain PyTorch, `mace-torch` or model files. **Register
Machines** builds the environment: on the **Codes** tab of the machine, select
**MLP (MACE)** and press **Set up...** next to **Program**. Give a folder on
that machine (`~/ecce-mlp` by default), then the PyTorch build:

- **CPU** (the default): about 1.5 GB in all; right for most machines.
- **NVIDIA GPU, CUDA**: several GB more. Choose it only when the machine
  that runs the calculations (on a cluster, the compute nodes) has an NVIDIA
  GPU.

ECCE then, on that machine:

1. creates a Python environment in `<folder>/venv` (this needs Python 3 with
   its `venv` module; on Debian or Ubuntu: `apt install python3-venv`);
2. installs PyTorch, the build you chose;
3. installs `mace-torch` and ASE;
4. downloads the default model, `medium-mpa-0`, into `<folder>/venv/cache`,
   where the job looks first, so compute nodes need no internet access;
5. checks that the new environment imports them and builds ECCE's
   optimiser and dynamics program, `ecce-mlp-driver`, into
   `<folder>/venv/bin` with the machine's C++ compiler (`c++`, C++17; on
   Debian or Ubuntu: `apt install g++`),

and sets **Program** to `<folder>/venv/bin/python`. A window shows the step
and the last line of the log, `<folder>/setup.log`; **Cancel** stops the
set-up. The CPU-only environment takes about 1.5 GB of disk and several minutes,
most of it the PyTorch download. For a cluster, choose a folder the compute
nodes can read (usually under your home directory): the set-up runs on the
login node over the machine's own connection.

The same steps without the window, on any Linux or macOS machine:

    sh $ECCE_HOME/scripts/ecce-mlp-setup ~/ecce-mlp

This builds the CPU version. For the GPU build name it, `cuda`; `auto` picks
CUDA when `nvidia-smi` finds a GPU on the machine where the script runs:

    sh ecce-mlp-setup ~/ecce-mlp medium-mpa-0 cuda

The script builds `ecce-mlp-driver` only when `ecce-mlp-driver.cpp` is in the
folder; copy it there from `$ECCE_HOME/scripts` first.

**Without `ecce-mlp-driver`** (no C++ compiler on the machine, or a
hand-made environment) the job falls back to ASE's optimisers and says so in
the output (`Engine: ASE`); Energy, Geometry and Vibration still work, but
there is no Molecular Dynamics. On the machine ECCE runs on, the driver
installed with ECCE is used.

To set up by hand instead, make an environment that has `ase` and
`mace-torch` and set **Program** to its Python, such as
`/home/you/mlp-venv/bin/python3`. Add `torch-dftd` if you want the D3
dispersion correction (the set-up does not install it). The runner itself is
written into the run directory by the job script, so ECCE need not be
installed on a cluster.

A model that is not in `<folder>/venv/cache` (another model, or a hand-made
environment) is downloaded the first time it is used, into the cache of the
user the job runs as; a node without internet access then needs it
downloaded beforehand.

## In the Calculation Editor

The Notes row under the controls says that **MLP energies are for screening,
not for reporting**. When a charge or a multiplicity above the lowest possible
one is set, it also says **The MACE potentials contain no charge or spin: these
settings do not affect the energy**.
The calculation can still be run: the potential sees a neutral closed-shell
structure.

## Theory: MACE

**Theory Details** has:

- **Program.** `ECCE-ML (included)` or `Python environment`, as described
  above. A calculation from an ECCE version without this choice keeps the
  Python environment.
- **MACE model.** The default is `medium-mpa-0`, trained on the Materials
  Project and Alexandria data and released under the MIT licence, as are
  `medium-0b3`, `small`, `medium` and `large`. The models marked (ASL)
  (`medium-omat-0`, `small-omat-0`, `mace-matpes-pbe-0`,
  `mace-matpes-r2scan-0`) are under the Academic Software License, which does
  not allow commercial use; the panel says so when one is chosen, and so does
  the output file. The model, its licence and the version of the program (ECCE-ML or
  `mace-torch`) are stored with the result and printed at the top of the output.
- **Compute on** (ECCE-ML only). *Automatic* times the graphics card and the
  processor on the structure at the start of an optimisation, a dynamics or a
  vibration run and uses the faster one; a single energy and `float64` stay on
  the processor. *Processor* never uses the card. *Graphics card (NVIDIA)* uses
  the card whenever it is available; see [Graphics card](#graphics-card).
- **Precision**, `float32` (the default) or `float64`. `float32` is faster
  on a CPU, and is enough for screening. Use `float64` for a
  tight optimisation near the minimum or to check a result.
- **D3 dispersion.** Adds the D3 correction of Grimme and co-workers, with
  Becke-Johnson damping, D3(BJ), to the energy, the forces and the stress of the
  model, in every run type. None of the models in the list has a dispersion
  correction in its training data, so the correction is not counted twice. It
  matters for layered crystals, molecular crystals and molecules on a surface:
  with `medium-mpa-0`, the distance between the layers of graphite is 3.37 Å
  with D3 and about 4.0 Å without (experiment: 3.35 Å).

  The parameters are those of the functional of the training data:

  | Model | Training data | D3(BJ) parameters |
  |---|---|---|
  | `small`, `medium`, `large`, `medium-0b3` | MPtrj: PBE, PBE+U | PBE |
  | `medium-mpa-0` | MPtrj and Alexandria: PBE, PBE+U | PBE |
  | `small-omat-0`, `medium-omat-0` | OMat24: PBE, PBE+U | PBE |
  | `mace-matpes-pbe-0` | OMat24, then MatPES-PBE: PBE | PBE |
  | `mace-matpes-r2scan-0` | OMat24, then MatPES-r²SCAN: r²SCAN | r²SCAN |

  r²SCAN itself describes part of the attraction at intermediate distances, so
  its correction is smaller than that of PBE. In a crystal, pairs of atoms up to
  40 bohr (21.2 Å) apart are included; in ECCE-ML their contribution fades out
  between 38 and 42 bohr, so that the energy has no jumps during dynamics or a
  cell relaxation. Three-body terms are not included. With the Python
  environment, the correction needs the `torch-dftd` package in the same
  environment; without it the job stops with a message saying so.

  For a model file of your own, line 1 of the input file must also contain
  `functional=pbe` or `functional=r2scan`. Do not add D3 to a model whose
  training data contain dispersion.

There is no basis set, charge or multiplicity: the potential knows only the
elements and the positions.

## Run types

**Energy** gives the energy, the forces and, for a periodic structure, the
stress, at the given geometry.

**Geometry** relaxes the atoms. **Runtype Details** has:

- **Optimizer**: FIRE (the default, robust for a poor starting structure) or
  BFGS (fewer steps near the minimum). Both follow ASE's algorithms and
  settings step for step, so they take the same path as ASE would.
- **Optimize the cell.** For a periodic structure the cell
  vectors and the atoms are relaxed together (the cell is varied through the
  logarithm of its deformation, as in ASE's `FrechetCellFilter`), so the
  volume and the shape change until the stress balances the pressure. This needs a
  cell: create one in the Builder's Periodic Builder, or the input is
  refused with a message. Without the tick the cell is kept.
- **External pressure** (GPa, 0 by default; with the cell relaxed only): the
  relaxation minimises the enthalpy E + pV, so the cell ends where the stress
  equals this pressure. A negative value stretches the cell.
- **Force limit** (eV/Å, 0.05 by default): the run has converged when the
  largest force on an atom, and with the cell relaxed the corresponding stress
  term, is below this.
- **Maximum steps** (200 by default) and **Time limit** in minutes (0 for
  none). A run that reaches either limit stops and keeps its last structure:
  the geometry trace, energy and forces are those of the last step, and the
  calculation ends as not converged so the result is not taken for a finished
  optimisation.

A large cell is slow on a CPU. A fixed-cell FIRE relaxation of a box with several
hundred atoms in `float64` can run for an hour or more without finishing. Use
`float32`, a time limit, a cluster with a GPU where one is available, and look
at the Progress box, which shows the step, the energy and the largest force
as the run goes. The number of CPU threads is the processor count chosen in
the Launcher.

**Vibration** gives the harmonic frequencies and normal modes at the given
geometry, for a molecule or a periodic structure. The Hessian is built from
central differences of the forces: each atom is moved by plus and minus a
small step along x, y and z, so the run takes 6N force calculations for N
atoms. **Runtype Details** has:

- **Displacement** (A, 0.01 by default): the step. Smaller steps follow the
  curvature more closely but magnify the noise in the forces; between 0.005
  and 0.02 A the frequencies agree to well within 1 cm⁻¹ for `float64`.

Optimise the structure first (a Geometry run, then a new calculation from its
last structure): at a geometry that is not a minimum the frequencies have no
meaning, and the output warns when the largest force is above 0.05 eV/Å. The
translations, and for a molecule the rotations, are removed from the Hessian
and listed first with a frequency of 0, as for the other codes; an imaginary
frequency is shown as a negative number. For a periodic structure the
frequencies are those at the centre of the Brillouin zone (the Gamma point)
of the cell as given: a larger supercell gives more of the phonon spectrum.
There is no dipole moment, so there are no IR intensities, and no
thermochemistry. The modes appear in the Builder's Vibrations panel like those
of the other codes. `float32` changes the frequencies by about 0.1 cm⁻¹ or
less for small systems; use `float64` to be sure.

**Molecular Dynamics** integrates Newton's equations with velocity Verlet,
for a molecule or a periodic box (periodic boundary conditions in all three
directions). The run starts from random velocities at the given temperature
(Maxwell-Boltzmann, with no overall drift). **Runtype Details** has:

- **Ensemble**: **NVT (Bussi thermostat)**, the default, keeps the
  temperature by rescaling the velocities stochastically (Bussi, Donadio and
  Parrinello, 2007), which samples the canonical ensemble; **NVE** keeps the
  total energy, with no thermostat.
- **Temperature** (K, 300 by default): the thermostat's, and the starting
  velocities' for NVE.
- **Time step** (fs, 1 by default): 1 fs for structures with hydrogen, up
  to 2 to 5 fs for heavier atoms only. A time step that is too long shows as
  a total energy that drifts in NVE.
- **Steps** (1000 by default): the length of the run is steps x time step.
- **Thermostat time constant** (fs, 100 by default; NVT only): how fast the
  temperature is brought back. Shorter holds it more tightly but disturbs the
  dynamics more.
- **Save a frame every** (steps, 10 by default): how often a structure goes
  into the trajectory and a line into the output. Each frame is stored, so
  keep the number of frames (steps / interval) to a few thousand at most.
- **Random seed** (1 by default): the same seed gives the same starting
  velocities and the same run.
- **Time limit** in minutes (0 for none): the run stops and keeps its last
  structure.

The output has one line per saved frame with the time, the potential,
kinetic and total energy and the temperature, and at the end the mean
temperature and the drift of the total energy (eV per atom per ps). In ECCE
the Builder's Geometry Trace plays the trajectory, and the energy plot is
against time in ps. **MD Summary** gives the final and the mean potential,
kinetic and total energy and temperature with their standard deviations, as
for ECCE-MD and GROMACS; the mean temperature is the one of the output, over
every step, and the other means are over the saved frames. The energy of an
MD frame is its total energy. The cell is fixed during MD; atoms that leave
the cell are not wrapped back, so molecules stay whole.

## The input file

The input is one file. Line 1 is `mlp` followed by the settings, and the rest
is the structure as extended xyz, with the cell in the `Lattice=` entry of the
comment line when there is one:

    mlp runtype=Geometry model=medium-mpa-0 dtype=float32 dispersion=off relax=cell optimizer=FIRE fmax=0.05 steps=200 timelimit=0
    2
    Lattice="4.0 0 0 0 4.0 0 0 0 4.0" Properties=species:S:1:pos:R:3 pbc="T T T"
    Na 0.0 0.0 0.0
    Cl 2.0 2.0 2.0

With ECCE-ML, line 1 also has `engine=ecce-ml`, and
`ecce-mlp-driver FILE.mlpin > FILE.mlpout` runs the file in a terminal.
A Vibration run adds `delta=<step>` to line 1, a cell relaxation
`pressure=<GPa>`, and a Molecular Dynamics run `runtype=MD` with
`ensemble=NVT|NVE timestep=<fs> temperature=<K> tau=<fs> mdsteps=<n>
every=<n> seed=<n>`.

## While it runs

The Progress box says "Loading the model" until the potential is ready, which
can take minutes. After that it shows the optimisation step and largest force,
the MD step, or the displacement of a Vibration run (three per atom); the last
two with the time left. An Energy run is one evaluation and shows "running".

## Results

The output lists each optimiser step with its energy and largest force, and
then the energy, the forces and the stress of the final structure. The same
structures are written to `ecce-mlp.extxyz` in the run directory.

In ECCE the energies are in Hartree like those of the other codes (the output
file prints eV). The forces are stored as a gradient, in Hartree/Bohr. The
stress is in kbar with the sign of the pressure, positive when the cell is
compressed, as for Quantum ESPRESSO. The Builder's Geometry Trace shows the
steps, with the cell when it changes.

## Site screening

Site screening asks where an extra ion or atom fits in a periodic host, or
which pair of atoms of one element is the easiest to remove. It makes one MLP
calculation per symmetry-distinct choice, plus the host itself, so that the
energies can be compared and the best few passed on to CP2K or Quantum
ESPRESSO.

Start from an MLP (MACE) calculation of the host with its cell; its run type,
model and cell relaxation are used for every site (a Geometry run with the
atoms relaxed and the cell fixed is the usual choice). In the Organizer,
right-click it and choose **Follow-up Calculations > Screen Adsorption Sites (MACE)...**. For a host set up for
another code, duplicate it as an MLP calculation first.

- **One atom per void**: the element to insert, and two distances.
  **Minimum distance to host atoms** (1.6 Å by default) keeps only voids at
  least that far from every atom of the host. **Minimum distance between
  sites** (1.0 Å by default) merges void positions closer than that into one.
- **Vacancy pairs**: the element whose atoms are removed in pairs, and
  **Maximum pair distance** (Å, 0 for no limit).

Positions that the host's symmetry makes equivalent are calculated once. The
symmetry is the host's space group found from its atoms (all operations that
map the cell onto itself within 0.05 Å); the number of equivalent positions in
the cell is listed as the site's weight. Voids are the points farthest from
their nearest host atom, moved onto their exact special positions. The cell
should be large enough that an inserted atom or a vacancy pair does not see
its own periodic images: use a supercell.

The calculations go into a new folder named after the host, and are launched
like any series (select the folder, Launch Selected).

**Site Screening Results** (right-click the folder) lists the finished sites
sorted by energy: E(host+X) − E(host) for an inserted atom, or E(host without
the pair) − E(host) for a vacancy pair, in eV, with the site's environment
(the nearest neighbours and their distances, and the coordination number:
the neighbours within 10 % of the nearest distance). As for a CREST ensemble,
rows selected in the table are superposed in the Builder, and **New
calculation from selected** passes them on to another code.

A site whose Geometry run stopped at its step limit before converging is
still listed, with the energy of its last structure, and marked **not
converged** in the Environment column; the report says how many there are.
Its energy is an upper bound for that site, so it may rank too high. Raise the
step limit of the host calculation and screen again if the order matters.
If the host itself did not converge, every difference carries that error.

These energies rank sites; they are not formation energies for a report.
The comparison is between structures with the same atoms, so the chemical
potential of X cancels only within one screen.

On the command line, `ecce-sites interstitial host.xyz --element Li` and
`ecce-sites vacancy host.xyz --element Cl --max-dist 6` print the distinct
sites (add `--out DIR` for one structure file per site); the host is an
extended xyz file with a `Lattice=` entry.

## References

1. I. Batatia, D. P. Kovács, G. N. C. Simm, C. Ortner, G. Csányi, *Adv. Neural
   Inf. Process. Syst.* **2022**, *35*,
   [arXiv:2206.07697](https://arxiv.org/abs/2206.07697)
2. I. Batatia et al., *A foundation model for atomistic materials chemistry*,
   [arXiv:2401.00096](https://arxiv.org/abs/2401.00096)

[How to cite ECCE](citing-ecce.md) has the reference for ECCE itself.
