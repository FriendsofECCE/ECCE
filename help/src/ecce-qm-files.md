# ECCE-QM input and output files

ECCE-QM is the Hartree-Fock and density functional program that comes with
ECCE, a built-in teaching engine for small molecules. ECCE writes its input
file for you when you launch a job, so you normally never type one. This page
describes the two files, for reading what a job did, for checking a
hand-edited input, and for running the program yourself.

- The input file is `ecceqm.qmin`.
- The output file is `ecceqm.qmout`.

The program is `ecce-qm`, installed in the `bin` folder of the ECCE client:

```
ecce-qm ecceqm.qmin
ecce-qm -o result.qmout --molden result.molden ecceqm.qmin
```

With no `-o`, the output goes to the terminal. `--molden FILE` also writes
the orbitals in Molden format (see below). The exit status is 0 when the SCF
converged, 1 when it did not, and 2 when the input was refused.

## The input file

The input is plain text, one keyword per line. Keywords may be written in
capitals or small letters. Everything after a `#` on a line is a comment.
A keyword the program does not know stops the job at once, and the message
names the line.

### Keywords

| Keyword | Value | Default |
|---|---|---|
| `title` | any text | none |
| `charge` | whole number | 0 |
| `multiplicity` | whole number, 2S+1 | 1 |
| `method` | `hf`, `svwn`, `pbe`, `r2scan`, `tpss`, `b3lyp`, `pbe0`, `tpssh`, `cam-b3lyp`, `wb97x`, `lc-wpbe` or `mp2`, optionally with `r`, `u` or `ro` in front | `hf` |
| `basis` | a basis set name from ECCE's library, such as `6-31G*` | `STO-3G` |
| `spherical` | `true` or `false` | `true` |
| `grid` | two whole numbers: radial points, angular points | `99 590` |
| `grid_prune` | `true` or `false`: thin the angular grid near the nuclei | `true` |
| `units` | `angstrom` or `bohr` (`au` also means bohr) | `angstrom` |
| `charges` | any of `loewdin`, `chelpg`, `mk`: extra atomic charges besides Mulliken (see below) | none |
| `density_fitting` | `true` or `false`: Coulomb and exact exchange with an auxiliary basis (see Density fitting on the ECCE-QM page) | `false` |
| `frozen_core` | `true` or `false`: MP2 leaves the core orbitals out of the correlation | `true` |
| `mp2_density_fitting` | `auto`, `true` or `false`: MP2 with a correlation-fitting set (RI-MP2); `auto` uses one when the basis has a set made for it | `auto` |
| `maxiter` | whole number | 150 |
| `runtype` | `energy`, `gradient`, `optimize` (or `opt`), `frequency` (or `freq`), `optfreq` (optimise, then frequencies at the optimised geometry), `ts` (transition-state search), `irc`, `refine_energy` or `refine_opt` (an `ensemble` block: single points or optimisations of every member, see Refining an ensemble below) | `energy` |
| `maxsteps` | whole number: geometry optimisation steps (energy and gradient evaluations) | 100 |
| `opt_conv` | `normal` or `tight`: optimisation convergence criteria | `normal` |
| `polarizability` | `true` or `false`: also compute the static polarizability tensor at the final geometry, by finite field (six more SCF calculations; see below) | `false` |
| `raman` | `true` or `false`: with `frequency` or `optfreq`, also compute Raman activities and depolarization ratios (see below) | `false` |
| `field_step` | number, in atomic units: electric field of the finite-field polarizability | 0.001 |
| `excited_states` | whole number: how many excited states of each spin to calculate at the final geometry (see below) | 0 (none) |
| `excited_spin` | `singlet`, `triplet` or `both` | `singlet` |
| `excited_method` | `tda` or `full`: the approximation for the excited states (see below) | `tda` |
| `hessian_step` | number, in bohr: displacement for the finite-difference frequencies | 0.005 |
| `numeric_hessian` | `true` or `false`: Hartree-Fock and LDA, GGA and global-hybrid DFT frequencies (closed shell or unrestricted) use the analytic Hessian; `true` forces the finite-difference one (used anyway for restricted open shell, other functionals, solvent, D3 and Raman) | `false` |
| `temperature` | number, in K: for the thermochemistry | 298.15 |
| `pressure` | number, in atm: for the thermochemistry | 1 |
| `symmetry_number` | whole number: rotational symmetry number for the thermochemistry | found from the geometry |
| `molden` | no value: accepted and ignored; the Molden file is written by the command line option `--molden` | none |
| `parallel_points` | `true` or `false`: with `frequency` or `optfreq`, run the displaced geometries at the same time (the environment variable `ECCE_QM_SERIAL` also runs them one after another) | `true` |
| `refine_window` | number, in kJ/mol: with `refine_energy` or `refine_opt`, refine only the members whose `source_energy_kcal` lies within this of the lowest | all members |
| `conv_energy` | number, in Hartree | `1e-10` |
| `conv_grad` | number | `1e-7` |

Four blocks follow the same rule, each closed by a line `end`:

- `geometry` is followed by one atom per line: the element symbol and the
  three coordinates, in the unit given by `units`. The symbol `X` is a dummy
  atom: it has no nucleus, electrons or basis functions and takes no part in
  the SCF, the integration grid, the charges, the dipole or the vibrations. It
  keeps its number, so the atoms are numbered as in the Builder, and it is
  listed in the geometry, the gradient (zero) and the charges (0). The
  vibration tables list the real atoms only.
- `constraints` holds one constraint per line and applies to `runtype
  optimize`:

  ```
  constraints
    bond 1 2 1.05
    angle 5 1 2 110
    torsion 3 1 2 4 90
    fix 3
  end
  ```

  `bond` takes two atom numbers and a length in the unit given by `units`,
  `angle` three atoms and a value in degrees, `torsion` (or `dihedral`) four atoms and a value
  in degrees, `fix` one atom that stays where it is. Atoms are counted from 1
  in the order of the geometry block, dummy atoms included. The value is
  optional; without it the constraint keeps the value of the starting
  geometry. A value that the starting geometry does not have is imposed before
  the first energy. A dummy atom that no bond, angle or torsion names is fixed
  in space; one that is named moves as the constraints require. The optimiser
  holds every constraint exactly at every step, and the gradient it reports
  as converged is the part not absorbed by the constraints.
  `optfreq` with constraints is refused: frequencies at a constrained
  geometry are not at a minimum. Optimise with the constraints, then run
  `frequency` without them.
- `scan` is a relaxed scan of one internal coordinate and applies to `runtype
  optimize`:

  ```
  scan
    torsion 3 1 2 4 60 180 13
  end
  ```

  The line is `bond`, `angle` or `torsion` with its atom numbers, then the
  first value, the last value and the number of points; both end values are
  points (60 to 180 in 13 points is a step of 10 degrees). Bond values are in
  the unit given by `units`, angles and torsions in degrees. Each point is a
  constrained optimisation that starts from the geometry and orbitals of the
  previous point; the starting geometry is brought to the first value before
  the first energy. Constraints in a `constraints` block stay in force at
  every point. The output has a table of the points (value, energy,
  whether the optimisation converged) and the optimised geometry of each.
- `basis_data` gives the basis set in full: a line `shell <element> <letter>`
  with the letter S, P, D, F, G, H or I, followed by one line
  `exponent coefficient` for each primitive of that shell.
- `ecp` gives effective core potentials, see
  [Effective core potentials](#effective-core-potentials).

A geometry block is required. Everything else has a default.

### Refining an ensemble

`runtype refine_energy` (a single point per member) and `runtype refine_opt`
(an optimisation per member) take the structures of an ECCE-SE conformer or
protomer search, or any list of geometries of one molecule, and re-rank them
with the method, basis set and solvent of the input, in one run. Instead of
`geometry` the input has one block:

    ensemble
    member 1 source_energy_kcal 0.00
    O 0 0 0
    ...
    member 2 source_energy_kcal 0.31
    O 0 0 0
    ...
    end

Each `member K` is followed by its atom lines, as in `geometry`; the atoms
must be the same, in the same order, in every member. `source_energy_kcal` is
needed only with `refine_window`. The members run one after another; a member
that fails (no SCF convergence, atoms on one point) is written as
`refine_failed K reason` and skipped, and the run fails only when every member
does. The usual output, with its energies, orbitals and optimisation trace, is
that of the lowest member alone. After it come `begin conformer_table`, one row
per refined member sorted by the new energy (rank, energy in Hartree, relative
kJ/mol and kcal/mol, `mirror_images` always 1, Boltzmann population at 298.15
K, and `source_rank`, the K of the member), and one `begin conformer` block per
row with the geometry, as ECCE-SE writes them. `progress refine member=k/N`
lines mark the members done.

### Methods

`method` names the functional. `hf` is Hartree-Fock; the others are density
functionals: `svwn` (Slater exchange with VWN5 correlation, `lda` is the same
thing), `pbe`, `b3lyp` (with the VWN5 form of the correlation, which is what ORCA uses; Gaussian's B3LYP differs slightly and is not offered)
and `pbe0`.

`r2scan` and `tpss` are **meta-GGAs** (they use the kinetic-energy density, no
exact exchange) and `tpssh` is a **meta-hybrid** with 10 % exact exchange. Energies,
gradients, optimisations, scans, `dispersion d3bj` and `density_fitting` work.
Frequencies are by finite differences of the gradient (6N runs), so they are
slower than for `pbe` or `b3lyp`. `excited_states` is refused with them. Without a
`grid` line they are integrated on 150 radial points instead of 99. A leading
`r` also means restricted, so `r2scan` is the functional and `rr2scan` is
restricted r²SCAN.

`cam-b3lyp`, `wb97x` and `lc-wpbe` are **range-separated hybrids**: the share of
exact exchange grows with the distance between two electrons.

| `method` | Exact exchange, short range | Long range | ω (1/bohr) |
|---|---|---|---|
| `cam-b3lyp` | 19 % | 65 % | 0.33 |
| `wb97x` | 15.8 % | 100 % | 0.30 |
| `lc-wpbe` | 0 % | 100 % | 0.40 |

They suit anions, long molecules and charge transfer. Energies, forces,
optimisations, scans and frequencies work. Frequencies and Raman take the slow
way, by moving each atom, and the calculation needs twice the memory of B3LYP.
ECCE-QM stops with a message if such a method is combined with
`density_fitting` or `dispersion d3bj`. `lc-wpbe` is the 2009
form of Weintraub, Henderson and Scuseria; the first form (2006) gives total
energies a few millihartree away, so compare only energies of the same form.

`mp2` is **second-order Moller-Plesset** perturbation theory on Hartree-Fock
orbitals: `mp2` or `rmp2` for a closed shell, `ump2` for an open shell (`mp2`
with a multiplicity above 1 also means UHF orbitals; `romp2` is refused). It
gives single-point energies only, so `runtype` must be `energy`; scans,
solvent, `dispersion d3bj`, `excited_states`, `polarizability` and `raman` are
refused with it. Core orbitals are left out of the correlation unless
`frozen_core false`. With cc-pVDZ, cc-pVTZ, aug-cc-pVDZ, def2-SVP and def2-TZVP
the integrals are density-fitted with the matching RI set; other basis sets
use the exact integrals, which limits them to small molecules.

A letter in front chooses the orbitals: `r` restricted (closed shell), `u`
unrestricted, `ro` restricted open shell. Without a letter the program takes
restricted for multiplicity 1 and restricted open shell for anything else. So
`hf` with multiplicity 3 is ROHF, and `ub3lyp` is unrestricted B3LYP.
In the Calculation Editor, **Theory** selects HF or DFT, the functional is in
**Theory Details**, and the tick for unrestricted orbitals puts the `u` in
front.

### Basis set

ECCE always writes the basis set into the input in a `basis_data` block, so a
job does not depend on a library on the machine that runs it, and a basis set
you edited in ECCE is the one that is used. The `basis` line then only names
the set in the output. If you run the program on an input without
`basis_data`, it looks the name up in ECCE's basis set files, where
polarisation sets are separate files: `6-31G*` is `6-31G` plus its `*` set.

### Effective core potentials

For heavy elements an effective core potential (ECP) stands for the inner
electrons and for most of the relativistic effects on the outer ones. The def2
sets need one for every element after Kr: it replaces 28 electrons in Rb to Xe,
46 in Cs, Ba and La, and 60 in Hf to Rn.

- A basis set taken from ECCE's basis set files by its name brings its own ECP.
- An input with a `basis_data` block needs an `ecp` block as well. Without it
  the job stops with *basis 'def2-SVP' needs an effective core potential for I*.

```
ecp
core I 28
potential local
2 19.45860900 -21.84204000
2 19.34926000 -28.46819100
potential s
2 40.01583500 49.99429300
end
```

`core` names the element and the number of electrons replaced. `potential local`
is the part that acts on all electrons. `potential s`, `p`, `d`, `f` and so on
are what is added to it for one angular momentum. Each line below is
`power exponent coefficient` and stands for the term
coefficient × *r*^(power − 2) × exp(−exponent × *r*²), in hartree and bohr. The
example is shortened: iodine has four potentials.

Total energies with an ECP lack the energy of the inner electrons. Compare them
only with energies that use the same ECP.

All run types work with ECPs. The second derivatives of the potential are
analytic, so frequencies, transition states and reaction paths cost about as
much as for a molecule of light atoms with the same number of basis functions.
Raman intensities, restricted open shells, meta-GGAs and range-separated
hybrids use finite differences of the gradient, as they do without an ECP.
Vibrational analysis and thermochemistry use the mass of the most abundant
isotope up to radon (NIST, Atomic Weights and Isotopic Compositions); Tc, Pm,
Po, At and Rn, which have none, use the mass numbers 98, 145, 209, 210 and 222.
Spin–orbit coupling is not included.

### Example: water, B3LYP, 6-31G*

This is the input ECCE writes for water with the B3LYP functional and the
6-31G* basis set. The long `basis_data` block is shortened here to the shells
of the hydrogen atoms and the first oxygen shells.

```
title water
charge 0
multiplicity 1
method b3lyp
spherical true

basis 6-31G*
basis_data
shell H S
  18.731137 0.0334946
  2.8253937 0.23472695
  0.6401217 0.81375733
shell H S
  0.1612778 1
shell O S
  5484.6717 0.0018311
  825.23495 0.0139501
  188.04696 0.0684451
  52.9645 0.2327143
  16.89757 0.470193
  5.7996353 0.3585209
  ...
end
geometry
 O     0.0000000000     0.0000000000     0.1173000000
 H     0.0000000000     0.7572000000    -0.4692000000
 H     0.0000000000    -0.7572000000    -0.4692000000
end
```

### Checking an input

The **Verify** button of the Calculation Editor checks this file. It reports
a missing geometry, a method or keyword the program does not have, a shell
line it cannot read, a block without its `end`, and a charge and
multiplicity that cannot both be true for the number of electrons. It cannot
tell whether a basis set from the library exists for every element.

## The output file

The output is plain text. Each line is a keyword and its value, and a few
parts are blocks that start with `begin <name>` and finish with
`end <name>`. The text after a `#` on a `begin` line explains the columns.
The last line is always `end_of_output`; a file without it is a job that did
not finish.

### Summary lines

For water at B3LYP/6-31G*:

```
program ecce-qm 0.1
title water
method b3lyp
reference rks
basis 6-31G*
spherical true
grid 99 590
charge 0
multiplicity 1
nbf 18
nalpha 5
nbeta 5
converged yes
iterations 9
energy_total -76.369668959397
energy_nuclear 9.189533762640
energy_one_electron -123.132992285354
energy_coulomb 46.899273345729
energy_exchange_hf -1.792380208889
energy_xc -7.533103573523
grid_electrons 10.000000025279
s_squared 0.000000000000
dipole_au -0.000000000000 -0.000000000000 -0.815482704756
dipole_debye -0.000000000000 -0.000000000000 -2.072750288606 2.072750288606
wall_seconds 0.32
threads 4
```

| Line | Meaning |
|---|---|
| `reference` | `rhf`, `uhf` or `rohf`; `rks`, `uks` or `roks` for a density functional |
| `nbf` | number of basis functions, which is also the number of orbitals |
| `nalpha`, `nbeta` | electrons of each spin |
| `converged`, `iterations` | whether the SCF converged, and in how many cycles |
| `energy_total` | the total energy, in Hartree; for MP2 the MP2 total |
| `energy_scf` | for MP2: the Hartree-Fock energy the correlation is added to |
| `energy_nuclear` | nuclear repulsion |
| `energy_one_electron` | kinetic energy and attraction to the nuclei |
| `energy_coulomb` | electron-electron Coulomb energy |
| `energy_exchange_hf` | the Hartree-Fock exchange that is part of the energy: the whole exchange for HF, the fraction in a hybrid functional, zero for `svwn` and `pbe` |
| `energy_xc` | the exchange-correlation energy of the functional (zero for HF) |
| `energy_x_dft`, `energy_c_dft` | the functional's exchange and correlation parts of `energy_xc`, at the weights the functional uses (DFT only; not for wB97X) |
| `energy_exchange_exact` | the Hartree-Fock exchange of the final occupied orbitals at full weight, for every method |
| `grid_electrons` | the number of electrons found by integrating the density on the grid; it should be very close to the true number, and is a check on the grid (DFT only) |
| `s_squared` | the spin expectation value S^2 |
| `dipole_au`, `dipole_debye` | the dipole moment vector, and in Debye its three components followed by its length |
| `wall_seconds` | time in the SCF, in seconds |
| `density_fitting` | the auxiliary basis and its number of functions; only in a run with density fitting |
| `energy_mp2_same_spin`, `energy_mp2_opposite_spin`, `energy_mp2_correlation`, `energy_mp2` | for MP2: the two parts of the correlation energy, their sum, and the MP2 total |
| `mp2_frozen_core`, `mp2_density_fitting`, `mp2_integrals`, `mp2_correlated_occupied`, `mp2_virtual`, `mp2_seconds` | for MP2: the settings, whether the integrals were fitted (and with which set), the orbitals correlated, and the time of the MP2 step |
| `threads` | the number of processor threads the run used |

The five energy parts add up to `energy_total` (to `energy_scf` for MP2). All energies are in Hartree,
as everywhere in ECCE.

### Atoms and Mulliken charges

```
begin atoms  # index symbol Z x y z (angstrom) mulliken_net_charge
0 O 8 0.000000000000 0.000000000000 0.117300000000 -0.797224003047
1 H 1 0.000000000000 0.757200000000 -0.469200000000 0.398612001524
2 H 1 0.000000000000 -0.757200000000 -0.469200000000 0.398612001524
end atoms
```

One line per atom, counted from 0: element, atomic number, position in
Å, and the Mulliken net charge. The charges add up to the charge of
the molecule.

When atoms have an effective core potential, a block `begin core_potentials`
follows: atom, element, electrons replaced, and the nuclear charge that is left.

### Other atomic charges

With the keyword `charges loewdin chelpg mk` (any of the three) the output has
one more block for each, in the same form, with the net charge per atom:

```
begin charges loewdin  # index symbol net_charge
0 O -0.651047134805
1 H 0.325523567403
2 H 0.325523567403
end charges
```

The blocks are `loewdin`, `chelpg` and `mk`. Löwdin charges come from the
orbital populations after symmetric orthogonalisation of the basis. CHELPG and
Merz-Kollman charges are fitted to the electrostatic potential on points around
the molecule, with the sum fixed to the charge of the molecule; the header of
the block gives the number of points. They differ from Mulliken charges, and
from each other, by amounts that depend on the basis set. In the Calculation
Editor the three are tick boxes in **Theory Details**, and the Viewer lists
them as methods of **Charges** beside Mulliken.

### Polarizability and Raman activities

With `polarizability true`, or `raman true` in a frequency run, the output has
the static dipole polarizability of the final geometry:

```
polarizability_field_step 0.001000000000
polarizability_isotropic 4.694934150974
polarizability_anisotropy 3.418529097586
begin polarizability  # rows xx xy xz / yx yy yz / zx zy zz (a.u., bohr^3)
2.698588703901 0.180182509339 0.004449254052
0.180182509339 6.626745686923 -0.047262469958
0.004449254052 -0.047262469958 4.759468062098
end polarizability
```

The tensor is the change of the dipole moment with a uniform electric field,
taken from the dipole moments at plus and minus the field step along each
axis (central differences, six extra SCF calculations started from the
field-free orbitals). It works with every method and reference. ECCE shows it
as the polarizability ellipsoid. In `raman true` runs the same calculation is
made at every displaced geometry of the frequency calculation, and the
derivatives along the normal modes give the activity S = 45 a'^2 + 7 g'^2 in
Å^4/amu and the depolarization ratio 3 g'^2 / (45 a'^2 + 4 g'^2), the
definitions ORCA prints. They are written in a block with a line for each of
the 3N modes, in the order of the `vibrations` block (zero for translations
and rotations):

```
begin raman  # index activity(A^4/amu) depolarization_ratio, rows as in vibrations
...
7 5.613610 0.526162
end raman
```

`raman` is refused for other run types. Within a set of degenerate modes
(methane, ammonia) the split into individual modes is arbitrary, so compare
the sum of the activities, not the single values. Against ORCA 6.1.1 the
polarizability agrees to 1e-3 bohr^3 per component and the activities to
0.1 %.

### Excited states

With `excited_states 2`, the output has the two lowest excited states of the
final geometry, singlets by default. `excited_spin both` gives two singlets
and then two triplets. Formaldehyde with B3LYP/def2-SVP:

```
excited_states_method TDA
excited_states_converged yes
begin excited_states  # index spin energy(hartree) energy(eV) wavelength(nm) oscillator_strength transition_dipole x y z (a.u.)
1 singlet 0.14794410 4.02576 307.98 0.00000000 0.00000000 0.00000000 0.00000000
2 singlet 0.30342500 8.25661 150.16 0.15270246 0.00000000 0.86884633 0.00000000
end excited_states
begin excited_transitions  # state from_orbital to_orbital coefficient weight, weights of 0.01 and above
1 8 9 0.999009 0.998020
2 8 10 0.997630 0.995266
end excited_transitions
```

Each state is a mixture of single excitations, one electron moved from an
occupied to an empty orbital. `excited_transitions` lists the main ones for
each state, with orbitals numbered from 1 in order of energy. The weight is the square of the coefficient, and all weights
of a state add up to 1. The method is CIS (configuration interaction with
single excitations) with Hartree-Fock, and TDA (the Tamm-Dancoff approximation
of time-dependent DFT) with a DFT method. Energies agree with ORCA 6.1.1 to
1e-6 hartree (CIS) and 4e-5 hartree (TDA), oscillator strengths to 0.1 %.

`excited_method full` solves the complete equations instead: time-dependent
Hartree-Fock (`TDHF` in the output) or time-dependent DFT (`TDDFT`). They also
count the opposite step, an electron moved back from an empty to an occupied
orbital. Oscillator strengths are better this way, which matters for the height
of a band; energies of singlets are often a little lower than with `tda`. Each step
takes about the same time as with `tda`, but more steps are needed. The weight of
a pair is then the square of its excitation less that of its de-excitation, and
the coefficient is the root of the weight.

The full equations fail when the ground state is not stable, which is common for
triplets with Hartree-Fock: the lowest energy is then an imaginary number. The
output says so in an `excited_states_note` and has no states of that spin. Use
`excited_method tda` for them.

- The energies are vertical: the atoms do not move.
- The oscillator strength says how strongly the state absorbs light. It is
  calculated from the transition dipole (length form). It is 0 for a triplet,
  because a transition from a singlet to a triplet is forbidden without
  spin-orbit coupling.
- CIS usually puts the states too high, often by about 1 eV. States in which an
  electron moves far away come out too low with LDA and GGA functionals, less so with `b3lyp`; the
  range-separated methods (`cam-b3lyp`, `wb97x`, `lc-wpbe`) are made for them.
- Diffuse (Rydberg) states need a basis set with diffuse functions.
- An open shell (a radical, a triplet ground state) needs the unrestricted
  method, with `u` in front of its name; see below. A solvent and improved virtual
  orbitals (`virtuals ivo`) are refused, and so is `runtype irc`.
- An energy of zero or below means that the closed shell is not the lowest
  solution. The output then has an `excited_states_note`.

The states are also in `results.h5`, as the tensors `excitation_energy`
(hartree), `excited_multiplicity`, `oscillator_strength`, `transition_dipole`
(states x 3) and `excitation_amplitude` (states x occupied x empty orbitals);
with `excited_method full` also `deexcitation_amplitude`.

An open shell, for example `multiplicity 2` and `method ub3lyp`, has one list of
states, and `excited_spin` has no effect. The second column says `unrestricted`.
Orbital numbers end in `a` (up spin) or `b` (down spin). The last column is
<S²>, the square of the total spin: 0.75 for a pure doublet, 2 for a triplet and
3.75 for a quartet. A value in between is a mixture, because single excitations
alone cannot describe every state of an open shell; do not trust such a state
too far. With `excited_method full` the output does not give <S²>. In `results.h5` the
tensors are `excited_s2`, `excitation_amplitude_alpha` and
`excitation_amplitude_beta` (the same for `deexcitation_amplitude`), and there is
no `excited_multiplicity`. Energies of radicals agree with ORCA 6.1.1 to 2e-5 hartree.

### Orbital energies and occupations

```
begin orbitals restricted  # index energy(hartree) occupation
1 -19.123747224922 2.000000000000
2 -0.997410433906 2.000000000000
3 -0.518447040204 2.000000000000
4 -0.366490089462 2.000000000000
5 -0.287294487557 2.000000000000
6 0.071506984861 0.000000000000
...
end orbitals
```

One line per orbital, from the lowest energy: its number, its energy in
Hartree and its occupation. With restricted orbitals the occupation is 2, 1
(an unpaired electron of a restricted open-shell calculation) or 0, and there
is one block, named `restricted`. With unrestricted orbitals there are two
blocks, `alpha` and `beta`, each with occupations 1 or 0. The highest
occupied and lowest empty orbitals, here 5 and 6, give the HOMO and the LUMO.

### Orbital coefficients

```
begin ao_labels  # index label, order of the MO coefficients
1 0O 1s
2 0O 2s
...
end ao_labels
begin mo_coefficients restricted  # one line per MO: index then nbf coefficients
1 -0.9950426140 -0.0279429372 0.0132556513 ...
...
end mo_coefficients
```

`ao_labels` names the basis functions: the atom number (from 0), its element,
the shell number and the function (`s`, `px`, `dxy`, ...). Each line of
`mo_coefficients` is one orbital: its number followed by its coefficient on
each of those basis functions, in the order of `ao_labels`. ECCE reads these
to draw the orbitals and the orbital diagram. There is one block for
restricted orbitals and two (`alpha`, `beta`) for unrestricted ones.

### Molden file

`ecce-qm --molden FILE input` writes the orbitals in the Molden format as
well, for programs that draw or analyse them. A job started from ECCE does not
write it. The file has the sections `[Atoms]` (in Å), `[GTO]` (the
basis set of each atom) and `[MO]` (for each orbital its energy `Ene=`, its
spin `Spin=`, its occupation `Occup=` and its coefficients). It uses spherical
d, f and g functions, so it needs `spherical true`. The keyword `molden` is
accepted in an input file but does nothing; use the command line option. Atoms
with an effective core potential are listed in a section `[Core]`.

### When a job does not converge

`converged no` and an exit status of 1 mean the SCF reached `maxiter` cycles
without meeting the energy and gradient limits. The orbitals in the file are
those of the last cycle and should not be used. Try another geometry, or a
larger `maxiter`.

### Size and speed

The two-electron integrals are kept in memory, so the size limit is memory:
about 250 basis functions need 4 GB. Integrals that cannot matter are skipped,
and the DFT grid is pruned (fewer angular points close to the nuclei). Pruning
changes a B3LYP energy by less than 1e-8 Hartree against `grid_prune false`; use `false` to compare with the full grid.

Wall-clock times on one machine (8 cores available, 3 used), 6-31G*,
before and after these changes:

| Molecule (basis functions) | Calculation | Before | After |
|---|---|---|---|
| benzene (102) | HF energy | 0.7 s | 0.7 s |
| benzene | B3LYP energy | 14 s | 6 s |
| benzene | B3LYP gradient | 21 s | 10 s |
| benzene | B3LYP geometry optimisation + frequencies | 28 min | 13 min |
| caffeine, 24 atoms (216) | HF energy | 24 s | 19 s |
| caffeine | HF gradient | 91 s | 58 s |
| caffeine | B3LYP energy | 188 s | 54 s |
| caffeine | B3LYP gradient | 280 s | 101 s |
