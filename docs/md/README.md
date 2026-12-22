# ecce-md: the built-in molecular dynamics engine (stage 1)

A small classical MD engine for teaching (#1031): a few thousand atoms on a
laptop, no other code needed. Stage 1 (#1178) is the core: Lennard-Jones,
Coulomb by Ewald summation, energy minimisation and NVE dynamics. ECCE does
not offer it yet: it is not registered as a code and not installed. Research
MD stays with GROMACS and LAMMPS.

Source `src/md/` (library `eccemd`, no wx; command line `ecce-md`), tests
`tests/md/`.

## Build

    cmake -S src/md -B build-md -G Ninja
    cmake --build build-md -j2
    ctest --test-dir build-md

or inside the ECCE build, where `ECCE_BUILD_MD` (ON) builds and tests it
without installing it. C++17, no dependencies; OpenMP is used if the compiler
has it. (On macOS the static libomp of `src/qm/CMakeLists.txt` is not visible
here; that has to be shared before ecce-md is packaged.)

## Units

kJ/mol, nm, ps, u, e, K and bar, as GROMACS. All conversion constants are in
`src/md/units.hpp`.

## Input

    title liquid argon
    runtype md              # energy (default), minimize or md (NVE)
    box 3.47                # nm; three numbers for a brick, none for no box
    cutoff 1.1
    timestep 0.002          # ps
    steps 10000
    temperature 94          # draws starting velocities
    seed 1
    trajectory argon.gro
    types                   # name, mass, charge, sigma, epsilon
    Ar 39.948 0 0.3405 0.99607
    end
    atoms                   # type, x, y, z in nm, then vx vy vz if wanted
    Ar 0.00 0.00 0.00
    Ar 0.26 0.26 0.00
    end

`ecce-md [-o OUT] [--threads N] input`; without `--threads`, `OMP_NUM_THREADS`
or all cores. Exit status 0, 1 for an error, 241 for a minimisation that ran
out of steps (as `ecce-qm`). Every keyword with its default is listed at the
top of `src/md/input.hpp`.

## What it computes

- **Lennard-Jones** within `cutoff`. `lj_cutoff shift`, the default, moves the
  pair energy to zero at the cutoff, so that the total energy of an NVE run is
  conserved. `tail` leaves the energy as it is and adds the correction for a
  uniform fluid beyond the cutoff to energy and pressure; use it to compare
  with experiment or with tabulated Lennard-Jones fluids. `cut` does neither.
  The forces are the same in all three.
- **Unlike pairs**: `mixing lorentz-berthelot` (default) or `geometric`; a
  `pairs` block sets single pairs.
- **Coulomb**: Ewald summation in a box, with conducting surroundings and the
  real-space part cut at `cutoff`. `ewald_accuracy` (1e-5) is the relative size
  of the first neglected term in both halves of the sum and sets everything
  else. A box with a net charge gets a uniform background and a warning.
  Without a box, the sum over all pairs.
- **Dynamics**: velocity Verlet. Starting velocities are drawn from `seed`,
  the same on every platform; the centre of mass is stopped and the
  temperature scaled to the value asked for. Temperature counts 3N-3 degrees
  of freedom. The structure cools as the lattice melts: a run started from a
  crystal at T ends near T/2.
- **Minimisation**: FIRE (default) or steepest descent, until no atom feels
  more than `min_fmax`.
- **Pressure** from the virial, also per axis; the averages at the end are over
  every step, not only the printed ones.
- **Trajectory**: `.gro` frames with velocities, atoms folded into the box.
- **Restart**: `write_restart` and `read_restart`, with all digits. The
  continued run differs from an uninterrupted one by rounding only.

With a given number of threads a run is reproducible to the last bit; another
number of threads changes the rounding, which grows with time as in any
chaotic system, so that long trajectories differ while averages agree.

The Ewald sum costs N^2 at a fixed cutoff: fine for some thousand charges, not
for more. The box edge must be at least twice the cutoff.

## Structure of the code

| file | contents |
|---|---|
| `system` | atoms, types, box, velocities, temperature |
| `neighbor` | cell list and neighbour list with a skin |
| `forces` | `ForceTerm`, `ForceField` (sum of terms), Lennard-Jones and real-space Ewald, pressure |
| `ewald` | reciprocal part, direct sum, table of erf(alpha r)/r |
| `integrate` | `Integrator`, `VelocityVerlet`, minimisers |
| `input`, `output`, `main` | keywords, restart, tables, trajectory |

Later stages: bonds and angles are further `ForceTerm`s, whose pairs also need
to be excluded from the neighbour list (and `-erf(alpha r)/r` added, from the
same table); a thermostat is another `Integrator`; constraints act inside the
Verlet step and add to the virial and to `removed_dof`. A barostat may change
`System::box` at any time: the neighbour list and the k vectors follow, the
atoms have to be scaled with it and the cutoff checked again.

## Checks

| test | what | result |
|---|---|---|
| `md_unit` | forces against finite differences of the energy, relative to the rms force | 8e-9 |
| | virial against the energy of a stretched box | below 1e-6 |
| | Madelung constant of NaCl (1.7475645946) | 1e-12; 4e-6 at the default accuracy |
| | a charge in its background, Coulomb energy for three cutoffs, cell list against all pairs, momentum, reversibility | |
| `md_reference`, `md_lammps` | energy, pressure and forces of 500 argon atoms and 512 ions against LAMMPS: stored numbers, and `lmp` itself where installed (else skipped) | argon: energy 1e-14, forces 1e-10; ions: 3e-10 and 6e-7 |
| `md_nve` | 864 argon atoms, 20 ps at 8, 4 and 2 fs | fluctuation of the total energy 0.030, 0.0077, 0.0020 kJ/mol (kinetic energy 966): the square of the time step |
| `md_threads`, `md_restart` | 1 against 4 threads; a run in two halves | rounding |
| `md_minimize`, `md_input` | Ar3 to -3 epsilon, both minimisers to the same NaCl lattice; mistakes in the input are named | |

Speed: `python3 tests/md/run_tests.py build-md/ecce-md speed`.
