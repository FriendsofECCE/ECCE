# ecce-md: the built-in molecular dynamics engine (stages 1 to 3)

A small classical MD engine for teaching (#1031): a few thousand atoms on a
laptop, no other code needed. Stage 1 (#1178) is the core: Lennard-Jones,
Coulomb by Ewald summation, energy minimisation and NVE dynamics. Stage 2
(#1179) adds a thermostat and a barostat (NVT, NPT). Stage 3 (#1180) adds
molecules: rigid water, bonds and angles, and a set of parameters. The
program comes with ECCE as the code ECCE-MD (#1181; `-DECCE_OFFER_MD=OFF` hides
it). Research MD stays with GROMACS and LAMMPS.

Source `src/md/` (library `eccemd`, no wx; command line `ecce-md`), tests
`tests/md/`.

## Build

    cmake -S src/md -B build-md -G Ninja
    cmake --build build-md -j2
    ctest --test-dir build-md

or inside the ECCE build, where `ECCE_BUILD_MD` (ON) builds, tests and
installs it (`bin/ecce-md`, about 0.3 MB). C++17, no dependencies; OpenMP is used if the compiler
has it. On macOS it links
the static libomp of `ecce-qm`.

## Units

kJ/mol, nm, ps, u, e, K and bar, as GROMACS. All conversion constants are in
`src/md/units.hpp`.

## Input

    title liquid argon
    runtype md              # energy (default), minimize or md
    ensemble nvt            # nve (default), nvt or npt
    box 3.47                # nm; three numbers for a brick, none for no box
    cutoff 1.1
    timestep 0.002          # ps
    steps 10000
    temperature 94          # of the thermostat, and of the starting velocities
    seed 1
    trajectory argon.gro
    types                   # name, mass, charge, sigma, epsilon
    Ar 39.948 0 0.3405 0.99607
    end
    atoms                   # type, x, y, z in nm, then vx vy vz if wanted
    Ar 0.00 0.00 0.00
    Ar 0.26 0.26 0.00
    end

Liquid water needs no coordinates:

    runtype md
    ensemble npt
    temperature 300
    pressure 1
    box 2.465
    cutoff 0.9
    lj_cutoff tail
    model spce              # types OW and HW and the molecule "water"
    fill water 500
    minimize_first yes      # the lattice of fill is far from a liquid
    timestep 0.002
    equilibration_steps 10000   # before the 50000, left out of the averages
    steps 50000

`ecce-md [-o OUT] [--threads N] input`; without `--threads`, `OMP_NUM_THREADS`
or all cores. Exit status 0, 1 for an error, 241 for a minimisation that ran
out of steps (as `ecce-qm`). Every keyword with its default is listed at the
top of `src/md/input.hpp`.

## Molecules

`model` reads a parameter set, and `molecule` describes a molecule of one's own:

    molecule propane
      atom CH3 0.154 0 0            # type and a geometry (used by fill only)
      atom CH2 0 0 0
      atom CH3 -0.0626 0.1407 0
      bond 1 2 0.154 rigid          # or a force constant, kJ/mol/nm^2
      bond 2 3 0.154 rigid
      angle 1 2 3 114 519.65        # degrees, kJ/mol/rad^2; or rigid
      exclude 2                     # the default
    end

- **Bonds and angles** are harmonic, with k/2 (r - r0)^2 and k/2 (theta - theta0)^2.
  Papers and programs that write K (r - r0)^2 give half of this k. There are no
  dihedral angles.
- **Excluded pairs**: atoms up to `exclude` bonds apart do not interact by
  Lennard-Jones and Coulomb forces. With 2, atoms joined by a bond or an angle; the
  ends of a chain of four (1-4) then interact in full. The reciprocal part of the
  Ewald sum contains every pair, so `erf(alpha r)/r` of the excluded ones is taken
  out again, with its force and virial.
- **Placing them**: `fill NAME N` puts N molecules, or single atoms of a type, on the
  free places of a lattice at random orientations; several `fill` lines mix.
  `atoms NAME` reads coordinates, whole molecules one after another. Molecules cut by
  the edge of the box are made whole. Coordinates with few digits are corrected to
  the exact rigid distances, and refused if a distance is wrong by more than 10%.
- **Rigid distances** are kept by solving the equations of a molecule together
  (M-SHAKE, Kraeutler et al. 2001) to 1e-13, and the velocities along them are removed exactly
  (RATTLE), at every step and in the minimiser. A rigid angle is a third fixed
  distance. Each takes one degree of freedom from the temperature. A straight rigid
  molecule (CO2) is not possible this way.
- **Time step**: 0.002 ps with rigid water, less with bonds that vibrate (0.0005 for
  SPC/Fw).
  At 0.002 ps the motion of rigid water's centres is about 2 K warmer than its rotation
  (298.8 and 296.6 K at 298 K), at 0.001 ps about 0.5 K; the total temperature is right.
- **Pressure** is that of the centres of the molecules: their kinetic energy and the
  forces between molecules. The end of the output also gives the pressure over atoms,
  with the constraint forces, which other programs print. For rigid molecules the two
  are the same number; with vibrating bonds only their means are.
- **The barostat** moves the centres and keeps shapes and rotation.
- The output gives the temperature of the centres and of the motion inside (rotation
  and vibration) apart.
- The trajectory has molecules whole, numbered and named as residues. The restart
  file knows which atoms form molecules; the continued run needs the same `model` and
  `molecule` lines, and ignores `fill` and `atoms`.

| model | contents | source |
|---|---|---|
| `noble-gases` | Ne, Ar, Kr, Xe | Rutkai, Thol, Span, Vrabec, Mol. Phys. 115, 1104 (2017), Table 1, column LJ |
| `spce` | rigid `water` | Berendsen, Grigera, Straatsma, J. Phys. Chem. 91, 6269 (1987) |
| `tip3p` | rigid `water` | Jorgensen et al., J. Chem. Phys. 79, 926 (1983) |
| `spcfw` | flexible `water` | Wu, Tepper, Voth, J. Chem. Phys. 124, 024503 (2006) |
| `nacl-spce`, `nacl-tip3p` | Na, Cl for that water | Joung, Cheatham, J. Phys. Chem. B 112, 9020 (2008), Table 5 |
| `trappe` | CH4 (one site), `ethane`, `propane`, `methanol` | TraPPE-UA: Martin, Siepmann, J. Phys. Chem. B 102, 2569 (1998); Chen, Potoff, Siepmann, J. Phys. Chem. B 105, 3093 (2001) |
| `kremer-grest` | `bead`, reduced units | Kremer, Grest, J. Chem. Phys. 92, 5057 (1990) |
| `cooke-lipid` | `lipid` of three beads, reduced units | Cooke, Kremer, Deserno, Phys. Rev. E 72, 011506 (2005) |

All use Lorentz-Berthelot mixing, the default. `noble-gases` and `trappe` were fitted
with the whole Lennard-Jones potential, so use `lj_cutoff tail` to compare with
experiment. The argon of the examples and tests here is an older one. Values in the
source are in `src/md/models.cpp`, converted to kJ/mol and nm.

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
  of freedom, less the rigid distances. The structure cools as the lattice melts: a run started from a
  crystal at T ends near T/2.
- **NVT and NPT**: next section.
- **Minimisation**: FIRE (default) or steepest descent, until no atom feels
  more than `min_fmax`.
- **Equilibration**: `equilibration_steps` before `steps`, on one time axis, by default
  with npt before npt and nvt otherwise (`equilibration_ensemble`), and the thermostat's
  own `equilibration_tau`. The line `production starts at step N, T ps` stands in the table
  where the averages start; the header says it too. The same ensemble throughout gives
  the bits of one longer run. After `read_restart` it means that many more steps.
- **Pressure** from the virial, also per axis; the averages at the end are over
  every step, not only the printed ones.
- **Trajectory**: `.gro` frames with velocities, atoms folded into the box.
- **Restart**: `write_restart` and `read_restart`, with all digits, the seed and
  the conserved quantity. Velocities in the file are kept even if the input has
  a `temperature` (`velocities draw` overrides that). The continued run differs
  from an uninterrupted one by rounding only. With `restart_every n` the
  neighbour list is rebuilt at every checkpoint, and a run continued from one,
  with the same `restart_every` and number of threads, has the same bits as the
  run that went on.

With a given number of threads a run is reproducible to the last bit; another
number of threads changes the rounding, which grows with time as in any
chaotic system, so that long trajectories differ while averages agree.

## Constant temperature and pressure

    ensemble npt
    temperature 120         # K
    thermostat_tau 0.1      # ps
    pressure 500            # bar
    barostat_tau 1.0        # ps
    compressibility 4.5e-5  # 1/bar, an estimate (default: water)
    barostat_every 10       # steps

**Thermostat**: stochastic velocity rescaling (Bussi, Donadio, Parrinello 2007).
All velocities are multiplied by one factor, drawn so that the kinetic energy
follows the canonical distribution. Chosen over a Nose-Hoover chain because it
is right for every system, also a small or stiff one in which a chain may fail
to explore its phase space, has one parameter and no variables of its own, and
lets a system far from the target relax without oscillation.

**Barostat**: stochastic cell rescaling (Bernetti, Bussi 2020), the same idea for
the volume: the relaxation of Berendsen's barostat plus the noise that gives the
right distribution of volumes. The three edges scale together. Each barostat step
is accepted or refused by a Metropolis test with its forward and backward
probability, an addition here: without the test the volume
of the argon below fluctuated too much, its variance by 9% with 10 steps (40 fs)
between barostat steps and by 45% with 40; with it by 1.6 and 0.9 +- 1.1%. The
output gives the share accepted. A run stops after 100 refusals in a row.
Berendsen's own is not offered: it suppresses the fluctuations, and this one equilibrates as fast.
`compressibility` sets the pace, together with `barostat_tau`, not the result;
the real relaxation time is `barostat_tau` times the true over the given value.
Every barostat step costs a new neighbour list and one more force calculation.
The box may not shrink below twice the cutoff; the run then stops and says so.
A run also stops when the pressure would change the volume by more than 10% in
one step: minimise or run NVT first.

**Conserved quantity**: the total energy minus what the thermostat and the
barostat put in. It is printed as `conserved` and would be constant with an
infinitely short time step. Thermostat and barostat steps are exact, so what is
left is the error of velocity Verlet: a fluctuation as that of the total energy
in NVE, which goes as the square of the time step. Use `lj_cutoff shift`: with `cut` and `tail` the energy jumps when a
pair crosses the cutoff, which shows here too.

**Pressure**: the momentum of the whole system is zero, and its kinetic part
counts 3N-3 degrees of freedom (N molecules), as in other programs. In NPT the mean of this
pressure is the pressure asked for. The output also gives the isothermal
compressibility from the volume fluctuation, <dV^2>/(<V> kT).

**Random numbers** are made anew from seed and step number at every step, by the
main thread: the same for any number of threads, and nothing to save.

Without a box, NVT keeps the direction of the angular momentum of the cluster.

Radial distribution functions and mean square displacements are not part of this
stage. ECCE has both for GROMACS: `mdanalysis` computes the displacements from
.trr and .xtc files, and the g(r) of the MD Analysis panel. Neither
reads the .gro trajectory without a GROMACS topology.

The Ewald sum costs N^2 at a fixed cutoff: fine for some thousand charges, not
for more. The box edge must be at least twice the cutoff.

## Structure of the code

| file | contents |
|---|---|
| `system` | atoms, types, box, velocities, temperature |
| `neighbor` | cell list and neighbour list with a skin |
| `forces` | `ForceTerm`, `ForceField` (sum of terms), Lennard-Jones and real-space Ewald, pressure |
| `ewald` | reciprocal part, direct sum, table of erf(alpha r)/r |
| `bonded` | bonds, angles, the Coulomb correction of excluded pairs |
| `constraints` | rigid distances: positions, velocities, virial |
| `models` | the parameter sets, as text of the input |
| `integrate` | `Integrator`, `VelocityVerlet`, minimisers |
| `ensemble` | `EnsembleVerlet`: thermostat, barostat, random numbers |
| `input`, `output`, `main` | keywords, restart, tables, trajectory |

## Checks

| test | what | result |
|---|---|---|
| `md_unit` | forces against finite differences of the energy, relative to the rms force | 8e-9 |
| | virial against the energy of a stretched box | below 1e-6 |
| | Madelung constant of NaCl (1.7475645946) | 1e-12; 4e-6 at the default accuracy |
| | a charge in its background, Coulomb energy for three cutoffs, cell list against all pairs, momentum, reversibility | |
| `md_reference`, `md_lammps` | energy, pressure and forces of 500 argon atoms and 512 ions against LAMMPS: stored numbers, and `lmp` itself where installed (else skipped) | argon: energy 1e-14, forces 1e-10; ions: 3e-10 and 6e-7 |
| `md_nve` | 864 argon atoms, 20 ps at 8, 4 and 2 fs | fluctuation of the total energy 0.030, 0.0077, 0.0020 kJ/mol (kinetic energy 966): the square of the time step |
| `md_unit` | an ideal gas under thermostat and barostat: mean and variance of kinetic energy and volume against their exact distributions, <(P-P0)V> = -kT | within 2 standard errors |
| `md_nvt` | 500 argon atoms, 120 K, 200 ps: mean and variance of the kinetic energy; energy and pressure against stored LAMMPS runs | next table |
| `md_npt` | the same fluid, 636 bar, 250 ps, started 4% too thin: pressure, density, compressibility | next table |
| `md_conserved` | rms of the conserved quantity over 40 ps at 8, 4 and 2 fs | NVT 0.038, 0.012, 0.004; NPT 0.042, 0.012, 0.006 kJ/mol (total energy: 30 to 40) |
| `md_threads`, `md_restart` | 1 against 4 threads; a run in two halves | rounding |
| | the same number of threads ten times; NPT continued from a checkpoint | the same bits |
| `md_unit`, molecules | rigid water, a chain with bonds, angles and a rigid bond, and ions in one box: forces and virial against finite differences | 1e-9 and 2e-9 |
| | molecular pressure against the energy when only the centres move with the box | 5e-9 |
| | molecules cut by the box edge; exclusions without a box; pressure over atoms of rigid molecules = over centres; reversibility | 1e-10 or better |
| | rigid molecules without interactions under the barostat: volume and its variance follow the number of molecules | within 2 standard errors |
| `md_reference`, `md_lammps` | 125 SPC/E (the pressure over atoms with `fix shake`) and 27 chains of four atoms against LAMMPS | energy 2e-8 or better, forces 2e-7, pressure 7e-8 |
| `md_water` | 216 SPC/E, NVE 8 ps at 2 and 1 fs | rms of the total energy 0.54 and 0.14 kJ/mol (kinetic energy 1660); drift 1e-4 and 3e-3 kT per atom and ns |
| | rigid lengths after 4000 steps; NPT continued from a checkpoint | 1e-14 nm; the same bits |
| `md_equipartition` | 216 SPC/E, 1 fs, only the sum thermostatted: temperatures of translation and rotation | 301.1(7) and 295(2) K, expected 300 |
| `md_models` | every parameter set, ions in water and mixtures: conserved quantity over 1000 steps | |
| `md_equilibration` | 20 + 40 steps give the bits of 60; the averages are those of the 40; the conserved quantity goes on into nve | |
| `md_beads`, `md_beads_lammps` | chains and lipids of beads: energy, pressure and forces of LAMMPS, stored and from `lmp` itself; forces against energy differences | 1e-8 or better |
| `md_beads_melt` | size of the chains and pressure of a melt against stored LAMMPS runs | within 4.5 standard errors |
| `md_beads_sheet` | a bilayer of 98 lipids after 100 tau; the same without attraction falls apart | |
| `md_minimize`, `md_input` | Ar3 to -3 epsilon, both minimisers to the same NaCl lattice; mistakes in the input are named | |

The averages are judged by their standard errors, from 25 blocks each: a
deviation above 4 of them fails, and so does an error too large for a useful test.

### Long validation of the ensembles

`tests/md/validate_ensembles.py`, 15 minutes on 4 cores. 500 argon atoms at
120 K, Lennard-Jones shifted at 0.85 nm, 4 fs. The reference is LAMMPS
(4 Feb 2025) with a Nose-Hoover chain, 4 ns at each density, stored in
`tests/md/ensemble_reference.json`. The exact mean kinetic energy is
746.81 kJ/mol; the variance is given over its canonical value.

NVT, 2 ns each:

| atoms/nm^3 | kinetic, kJ/mol | variance | potential, kJ/mol | LAMMPS | pressure, bar | LAMMPS |
|---|---|---|---|---|---|---|
| 18 | 746.79(30) | 1.009(11) | -2093.7(2) | -2093.9(2) | 257.4(11) | 256.0(7) |
| 19 | 746.58(26) | 0.995(9) | -2203.0(2) | -2203.2(2) | 417.1(9) | 416.3(9) |
| 20 | 746.98(27) | 1.009(11) | -2307.0(3) | -2307.4(2) | 639.4(12) | 636.3(9) |
| 21 | 746.47(27) | 0.994(8) | -2401.8(3) | -2402.1(2) | 940.2(15) | 938.3(8) |
| 22 | 747.07(32) | 0.996(10) | -2485.5(4) | -2485.0(3) | 1334.1(21) | 1336.0(12) |

NPT, 4 ns each. Expected values from the LAMMPS pressures: the polynomial P(V)
through the five points gives p(V) ~ exp((integral P dV - P0 V)/kT), and that the
mean density and the variance of the volume.

| P0, bar | mean pressure | density, 1/nm^3 | expected | compressibility from <dV^2>, 1e-4/bar | expected | kinetic variance |
|---|---|---|---|---|---|---|
| 416 | 413.6(9) | 18.982(7) | 18.988(6) | 2.78(6) | 2.84(9) | 1.002(6) |
| 938 | 937.3(10) | 20.989(4) | 20.993(3) | 1.36(2) | 1.37(4) | 1.000(8) |

The largest deviation is the mean pressure at 416 bar, 2.7 standard errors, in a
run whose mean kinetic energy also came out 2.7 low (one seed); eight further
runs of 3 ns at 938 bar average to +0.9(4) bar.

### Long validation of rigid water

`tests/md/validate_water.py`: 500 SPC/E at 300 K and 1 bar, 0.9 nm with the tail
correction. `gromacs` makes a reference, `water_reference.json`; `ecce` compares
density and energy with it and with the literature, 0.9968(2) g/cm^3 (Sega and
Dellago, arXiv:1612.03296, Table 1: 300 K, dispersion without a cutoff); `steps`
measures the temperatures of translation and rotation at 0.5, 1 and 2 fs.

| | time step | density, g/cm^3 | potential energy, kJ/mol per molecule |
|---|---|---|---|
| ecce-md, 1 ns | 2 fs | 0.9971(6) | -46.605(13) |
| ecce-md, 1 ns | 1 fs | 0.9981(6) | -46.665(11) |
| GROMACS, 4 ns | 2 fs | 0.9983(4) | -46.711(5) |
| GROMACS, 3 ns | 1 fs | 0.9976(4) | -46.704(6) |
| literature | | 0.9968(2) | -46.576(1), Paschek, cond-mat/0312252 |

At 2 fs the potential energy lies 0.11 above GROMACS's, at 1 fs 0.04; with an error
that goes as the square of the step the limits are -46.685(15) and -46.701(9), the
same within one standard error. So 2 fs costs 0.2 % in the energy. Temperatures of
the centres and of the rotation: 300.9(3) and 299.2(3) K at 2 fs, 299.8(3) and
300.3(4) at 1 fs, 300.6(3) and 299.7(2) at 0.5 fs.

One configuration of 500 SPC/E (300 K, box 2.465 nm, cutoff 0.9 nm with the tail)
in both programs, kJ/mol; GROMACS 2025.2 in double precision, `ewald-rtol` 1e-7:

| | ecce-md | GROMACS |
|---|---|---|
| Lennard-Jones with the tail | 4511.910 | 4637.329 - 125.497 = 4511.831 |
| Coulomb: real space with exclusions, reciprocal | -28013.345 | -28431.809 + 418.462 = -28013.347 |
| potential | -23501.435 | -23501.516 |

The 0.08 is the repulsive part of the tail, which GROMACS leaves out. The pressure is
42 bar here and 33 there (`md-vv`, 1 fs), as near as the first step of GROMACS allows:
its kinetic energy is off by a term linear in the step. With `integrator=md` the
stored velocities count as half a step old and the pressure is 760 bar. LAMMPS, above,
is the sharp test of the pressure.

A trial of 0.1 ns at 2 fs gave 0.9976(16) g/cm^3 and -46.61(3) kJ/mol per molecule;
Paschek, arXiv:cond-mat/0312252, Table II, has 0.9984(1) and -46.576(1) (500 SPC/E,
300 K, 0.9 nm, PME, 2 fs, no polarisation term). A GROMACS trial of 0.5 ns gave
0.9989(8) and -46.70(1).

### Speed

`python3 tests/md/run_tests.py build-md/ecce-md speed`. SPC/E with a cutoff of
0.9 nm on a machine that was also doing other work, in steps/s:

| waters | 1 thread | 4 threads |
|---|---|---|
| 500 | 156 | 438 |
| 2000 | 13 | 45 |

With 2 fs, 500 waters make 100 ps in two minutes. For 2000 waters the reciprocal sum
takes about 70% of the time at 0.9 nm. More in real space helps little, because the
neighbour list grows with the cube: 46, 56, 53 and 52 steps/s at a cutoff of 0.9, 1.1,
1.3 and 1.5 nm. A factor of two needs a mesh (PME).
