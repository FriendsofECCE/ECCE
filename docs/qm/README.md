# ecce-qm: the built-in HF/DFT engine (stage 1)

A small quantum chemistry engine for teaching-size molecules (tens of atoms
at most), shipped with ECCE so that a calculation needs no external code.
Stage 1 is single-point energies and orbitals; stage 2 (below) adds analytic
gradients and geometry optimisation; stage 3 harmonic frequencies, IR
intensities and thermochemistry; stage 4 registers it in ECCE as the code
ECCE-QM.

Source `src/qm/` (library `eccems`, no wx; command line `ecce-qm`), tests
`tests/qm/`.

## Build

    cmake -S src/qm -B build-qm -G Ninja
    cmake --build build-qm -j2
    ctest --test-dir build-qm             # qm_unit, qm_scf_quick, qm_scf

or inside the ECCE build, where `ECCE_BUILD_QM` is ON by default and
`ecce-qm` is installed in the client package (`bin/ecce-qm`).

| dependency | how | licence |
|---|---|---|
| libcint 6.1.3 (integrals) | always fetched (not packaged in Debian) | Apache-2.0 |
| libxc 7.0.0 (functionals) | system `libxc-dev` (>= 5.1, Debian: `apt install libxc-dev`) if found, else fetched; `-DECCE_QM_VENDOR_LIBXC=ON` forces the fetch | MPL-2.0 |
| Eigen 3.4.0 (linear algebra) | system `libeigen3-dev` if found, else fetched | MPL-2.0 |
| OpenMP | the compiler's own; on macOS LLVM's libomp 21.1.8, static, from `packaging/macos/build-deps.sh` (#1200) | Apache-2.0 with LLVM exception |

The Lebedev angular grids (`lebedev_data.inc`) are generated from
`scipy.integrate.lebedev_rule` (BSD-3, derived from the Lebedev-Laikov tables)
by `src/qm/tools/gen_lebedev.py`; scipy is not needed to build.
Everything is static, so the same CMake works on Linux, macOS and MSYS2
(not yet tried on the last two).

## Input

    title water
    charge 0
    multiplicity 1
    method b3lyp          # hf svwn pbe r2scan tpss b3lyp pbe0 tpssh cam-b3lyp wb97x lc-wpbe mp2; prefix r, u or ro (rhf, uhf, rohf, rob3lyp ...)
    basis def2-SVP        # any ECCE library name: 6-31G*, STO-3G, def2-TZVP, ...
    spherical true        # default; false = Cartesian d, f
    grid 99 590           # radial x Lebedev points per atom (DFT)
    runtype optimize      # energy (default), gradient, optimize, frequency, optfreq, refine_energy or refine_opt
    geometry              # angstrom (units bohr to change)
    O 0 0 0.1173
    H 0 0.7572 -0.4692
    H 0 -0.7572 -0.4692
    end

`ecce-qm [--basis-dir DIR] [--molden FILE] [-o OUT] [-v] [--probe x y z] input`.
Basis sets are read from ECCE's own `data/admin/basissets/*.BAS`
(`ECCE_BASIS_DIR`, `$ECCE_HOME/data/admin/basissets` or `--basis-dir`).
ECCE stores polarisation sets as separate files, so `6-31G*` means
`6-31G.BAS` plus `6-31GS.BAS`, `6-31G**` adds `6-31GSS.BAS`; `a+b` combines files
explicitly. `+` and `*` in a name are written P and S in the library, so
`6-31+G*` is `6-31PGS-AGG.BAS`; where a whole-set `-AGG` file exists it is
preferred (the plain `AUG-CC-PVDZ.BAS` holds only the diffuse functions), and
an augmented name with no complete set is refused. A set
that the library's index `ECPOrbital` pairs with a `.POT` file (def2 with
`DEF2_ECP.POT`) brings its ECPs.
Without a prefix the reference is restricted for multiplicity 1 and
restricted-open otherwise.

## What it computes

* RHF, UHF, ROHF; Kohn-Sham equivalents with SVWN (Slater + VWN5), PBE,
  B3LYP (libxc `HYB_GGA_XC_B3LYP5`, i.e. VWN5, as ORCA and GAMESS; Gaussian's
  B3LYP uses VWN3 and gives different energies; not provided), PBE0.
* Meta-GGAs r2SCAN and TPSS and the meta-hybrid TPSSh (10 % exact exchange), from
  libxc with the kinetic-energy density tau (#1570). Energy and analytic gradient;
  frequencies by finite differences of the gradient; density fitting and D3(BJ) work;
  excited states are refused (no response kernel). The method keyword `r2scan`
  starts with the restricted prefix: parsers strip a prefix only when the rest is a
  functional name.
* Range-separated hybrids CAM-B3LYP, wB97X and LC-wPBE (libxc
  `HYB_GGA_XC_CAM_B3LYP`, `HYB_GGA_XC_WB97X`, `HYB_GGA_XC_LC_WPBE_WHS`):
  energy and analytic gradient, with the exchange over erf(omega r)/r from a
  second set of stored integrals, so twice the memory. The fractions and omega
  are read from libxc. libxc has two forms of LC-wPBE, 3 to 11 mEh apart for small
  molecules; the older one (`HYB_GGA_XC_LC_WPBE`) has steps in its energy that
  put gradients off by 1e-5 hartree/bohr and is not used. Second derivatives
  come from finite differences of the gradient; density fitting
  and D3(BJ) are refused. Numbers: `tests/qm/range_separated`.
* Initial guess: spin-averaged atomic HF densities; Pulay DIIS (8 vectors);
  convergence |dE| < 1e-10 and max orbital gradient < 1e-7.
* Two-electron integrals in core (8-fold packed), so the size limit is memory:
  benzene def2-SVP (114 functions) needs 170 MB, about 250 functions 4 GB.
* DFT grid: Treutler-Ahlrichs M4 radial points x Lebedev, Becke partition
  with Bragg-radius size adjustment. Default 99 x 590 per atom, with the angular
  grid thinned close to each nucleus (SG-1 style regions; `grid_prune false` for the full grid).
  Shell-pair Schwarz screening (1e-12) of the two-electron integrals and gradient.
* Speed of the grid (#1473): basis functions, matrix products and sums run in
  AVX2 + FMA loops where the processor has them (`kernels.hpp`; `-v` names the
  set in use, `ECCE_QM_SIMD=base` takes the plain one). A closed-shell SCF of
  elements up to Ar does most cycles on a 40 x 110 grid corrected to the full
  one, and ends only on a full-grid cycle; open shells, heavier elements and
  small HOMO-LUMO gaps use the full grid throughout. The CPHF equations of the
  second derivatives take the response of Vxc on a 50 x 194 grid, which moves
  frequencies by at most 0.06 cm-1 in the cases tried (`ECCE_QM_FULL_GRID` in the
  environment: always). The results are the same within the convergence of the
  SCF (`tests/qm/grid_speed_test.py`, ctest `qm_grid_speed`).
  `ECCE_QM_TIMING=1` prints the wall time of each part to stderr. These three
  variables are for tests and diagnosis.
* SCF beyond Ar (#1544): closed-shell and unrestricted runs start with ADIIS and
  a level shift of 0.5 Eh until the orbital gradient is below 0.1, then DIIS
  as for light elements (`tests/qm/scf_cycles_test.py`, ctest `qm_scf_cycles`).
* Single precision (#1544): the density-fitted exchange until the orbital
  gradient is below 1e-3, and the fitted response in the coupled-perturbed
  iterations. The last cycles, the right-hand sides and the last response are
  double (ctest `qm_single_precision`). `ECCE_QM_DOUBLE=1` does everything in
  double. `ECCE_QM_CARD=1` gives the single-precision part to an NVIDIA card
  (`card.cpp`, src/gpu; off by default); without a card, or with too little
  memory on it, the processor goes on. After a change of `gpu_kernels.c` or
  `src/gpu/gemm_kernel.h` run `src/gpu/make_ptx.sh`.
* Output: total and component energies, orbital energies and occupations,
  MO coefficients, Mulliken net charges (Loewdin, CHELPG, MK on request), dipole, <S^2>; a Molden file.

### Effective core potentials (#1197)

`src/qm/ecp.cpp`: semilocal ECPs, `U_L(r) + sum_lm |lm>(U_l - U_L)<lm|`.
The local part is analytic: libcint's three-centre overlaps with s functions on
the centre, an r^-1 or r^-2 term written as a sum of about 110 Gaussians. The
projected part is integrated on spheres about each centre (radial map
r = exp(t - exp(-t)), step 0.025), each shell on its own angular points around
the axis to its atom. A fixed Lebedev set is not enough: the 1s functions of F
are a narrow spot on a sphere about Na, and with 974 points the energy of NaF
(LANL2DZ) moved by 1e-4 Eh when the molecule was turned.
`Atom::core` holds the electrons replaced, `nuclear_charge()` is
what the SCF, gradient, charges and solvent see; `Z` keeps naming the element
(grid, radii, D3, masses). The gradient
differentiates the same expressions.
Definition: the library's `.POT`, or an `ecp` block when the input has
`basis_data` (format in `src/qm/input.hpp`). Not yet: Hessians (frequencies,
`ts`, `irc`), Raman. Reference numbers: `tests/qm/ecp/README.md`.

### Free atoms (#797)

* The energy of an atom with an open p or d shell hardly changes when the shell
  is turned (only through the grid), so an ordinary SCF drifts at a gradient of
  1e-6, and rounding decides which members of the shell are filled.
  `solve_atom` (`scf.cpp`, `atom.cpp`) removes both: every orbital is kept even
  or odd in x, y and z, which no rotation does. For p^n, and mostly for
  d^n, the lowest high-spin determinants can be written that way.
* It starts every distinct occupation of the valence shell (4s and 3d together:
  66 for triplet Ti) from the orbitals of the spherically averaged atom and
  keeps the occupied orbitals by overlap. A 60 x 194 grid sorts them, and the
  best (up to four) are converged on the full grid.
* 4s and 3d orbitals of one symmetry can mix, which none of these starts holds.
  For 10 to 14 electrons of one spin, two more sets of starts therefore go
  downhill in energy (`descend`, L-BFGS on orbital rotations) on the small grid:
  the solutions above with an even orbital turned by 45 degrees into an empty
  one, and determinants with a threefold axis (D3d, `trigonal_frame`: a1
  orbitals and whole e pairs), in which PBE puts Co 4 mEh, Fe (ROKS) 3 mEh and
  Ti 0.3 mEh lower than with fixed parity (def2-SVP).
* An atom uses the grid without pruning: a 3d shell has its maximum where the
  pruned grid has 50 points, and its energy then depends on its direction by
  1e-4 Eh.
* Output: `atom_configuration 1s2 ... 3d2 4s2` (from the overlap with the averaged
  shells) and `atom_configurations_compared N` (occupations; the 4s-3d mixtures are not
  counted). No second start follows.
* Not for ghosts, a field, `guess_mix`, more than 18 electrons of one spin (Kr)
  or given orbitals without this symmetry: those take the ordinary SCF.
* Check of the result: 60 random 4s-3d determinants per case, taken downhill
  without any symmetry, found nothing lower by more than 0.014 mEh, the noise of
  the small grid (Sc, Ti, V, Mn to Cu; HF, B3LYP, PBE; restricted and unrestricted;
  def2-SVP, ground-state multiplicity). Other basis sets, ions and spin states
  were not searched this way.
* `ECCE_QM_ATOM_STATES=off` gives the ordinary SCF, `=all` converges every start
  on the full grid (`-v` prints each energy).

### Stability check beyond Ar (#1546)

* A converged closed-shell or unrestricted solution of a molecule with an atom
  beyond Ar, started from atoms, is checked for stability: the lowest eigenvalue
  of the orbital Hessian (real rotations within the reference), by Davidson
  steps on forward differences of the orbital gradient (one Fock matrix each,
  usually 4 to 10). A negative Ritz value proves a lower solution nearby; the
  SCF starts again a little downhill along its vector, with ADIIS and its
  level shift until 2 mEh below (plain Roothaan steps went back to the saddle
  point), and keeps the result when it is lower by more than 5e-5 Eh. Output
  line `scf_stability ...`. `ECCE_QM_STABILITY=off` switches it off, `on`
  checks light molecules too (tests only).
* Beyond Ar the SCF starts with ADIIS. When that start ends unconverged, more
  than 10 mEh above what the second start found, or on a saddle point the
  stability check could not leave, the start with Pulay's method alone is run
  too and the lower converged solution kept ([Ni(H2O)4]2+ triplet HF: 34 mEh,
  FeO B3LYP: 7 mEh lower). `ECCE_QM_NO_ADIIS=1` starts without ADIIS (tests).
* Restricted open shells are not checked; a restricted open shell that ends
  more than 1 mEh above a determinant it passed is reported as not converged,
  with a `convergence_note`.

### Second start at a small gap (#1476)

* `run_scf`, started from the atomic densities, starts again from the converged
  orbitals with one occupied and one empty orbital turned by 45 degrees when
  their gap is below `small_gap_limit` (0.40 Eh for Hartree-Fock, 0.05 Eh + 0.3 Eh x
  fraction of exact exchange for DFT), and keeps the lower energy (by more than
  5e-5 Eh, the noise of a turned atomic shell on the grid). A lower solution is
  tried in turn, three rounds at most. A start that comes back to the solution
  it left is ended early; none takes more than 100 cycles.
* Closed shell: the pair turns in both spins, so the run stays closed. UHF/UKS:
  alpha and beta in turn; an unpolarised singlet turns both alike and stays
  unpolarised (`guess_mix` asks for a polarised one). ROHF/ROKS: open shell with
  virtual (alpha Fock matrix), doubly occupied with open shell (beta), doubly
  occupied with virtual; a negative gap (O 2p4) is left alone.
* Never from given orbitals, so optimisation steps, scan and IRC points,
  displaced geometries, field points and `read_orbitals` keep their state.
* Output: `second_start ...`; the note goes to stderr when a lower solution was kept.
  `iterations` counts all starts. Integrals and grid are shared by them.
* Tests: `qm_second_start`, `qm_state_sweep`.

### Orbitals of equal energy (#1495)

At the end of a converged SCF (and again after improved virtuals), `align.cpp`
turns the orbitals of each set of equal energy and equal occupation within the
set. The density does not change; the members of a set get one energy, their mean.

* **Set**: neighbours less than 1e-4 Eh apart; in an open shell never across
  occupations or spins. The DFT grid splits a set by up to 2e-5 Eh in a tilted
  molecule (SF6), a geometry typed to 0.001 Å by about 1e-4 Eh (benzene). A wide
  limit is safe: members that only lie close in energy have different symmetry, or
  are separated by their own energies, and keep their own energy.
* **Axes** (`symmetry_frame`): z is the main axis; with several (tetrahedron,
  octahedron) one of three perpendicular fourfold or else twofold axes. x is a
  twofold axis or lies in a mirror plane, through the atoms nearest the centre
  (benzene: through atoms, not bonds; a complex: along a metal-ligand bond). Of
  equivalent axes, one that lies along an axis of the input is taken, so a complex
  drawn on the axes has its d_z2 along z; otherwise the order of the atoms
  decides, whatever the orientation.
* **Splitting**: the set is diagonalised in the smallest turn about z (with and
  without reflection), then in the reflections and half turns of x, y and z.
* **When these cannot decide** (a pure threefold axis; part of the fivefold sets
  of an icosahedron): the first member takes the whole amplitude at the first
  atom where there is any, the next vanishes there. Around a linear molecule the
  input's x or y direction is used.
* **Sign**: positive beside the first atom where the orbital has any amplitude,
  on the side of positive x, y and z.
* **Left alone**: a molecule without degenerate representations, and a set that
  the symmetry does not map onto itself (one electron in a pair of pi* orbitals).
* `ECCE_QM_RAW_ORBITALS=1` switches it off, for tests. Test: `qm_align`.

### Density fitting (`density_fitting true`, #1472)

Coulomb and exact exchange with an auxiliary basis in the Coulomb metric
(RI-JK), `src/qm/df.cpp`: B = L^-1 (P|mn), (P|Q) = L L^T, kept in memory (naux x
n(n+1)/2 doubles at most: pairs mn without overlap are left out). J = B^T (B D), K from the half-transformed B with the occupied
orbitals. The energy, its gradient, the second derivatives and the CPHF
response all belong to the same fitted energy, so every run type is
consistent; the XC part, the one-electron terms and the atomic guess are as
without fitting. RHF, UHF, ROHF and the Kohn-Sham equivalents; spherical
functions only. Off by default.

* The fitting set follows from the orbital basis (`kPairings` in `df.cpp`); a
  basis not listed, or an element the set lacks, is an error. It is read from
  the library even when the orbital basis is written in the input.
* def2-SVP, def2-TZVP: def2-universal-JKFIT; cc-pVTZ: cc-pVTZ-JKFIT, both made
  for these sets. STO-3G, 3-21G, 6-31G, 6-31G*, 6-31+G*, 6-311G*, cc-pVDZ and
  aug-cc-pVDZ use def2-universal-JKFIT, which was not made for them; they are
  allowed on the measured errors (help page; `tests/qm/df_test.py`).
* The sets (H-Kr; `data/admin/basissets/*-jkfit.BAS`, source and version in the
  `.meta` files) come from the Basis Set Exchange, version 1 of each, BSD
  3-Clause (`third_party/basis-set-exchange/LICENSE`), which names Turbomole
  7.3 as their origin.
* Output: `density_fitting <set>  # <n> functions`; nothing for an exact run.
  `density_fitting_note` when the gap between occupied and empty orbitals is
  below 0.05 Eh + 0.3 Eh x (fraction of exact exchange): another SCF solution
  is possible, and an exact run would check it.
* Never subtract a fitted total energy from an exact one.
* Tests: `qm_density_fitting` (ORCA 6.1.1 RI-JK with the same sets,
  `df_oracle.json`; reactions; refusals), `qm_gradient_fitted`, `qm_fitted_hessian`
  (finite differences), `qm_df_deck` (setting, counterpoise decks, import),
  `qm_state_sweep`.

### MP2 (`method mp2`, #1570)

Second-order Moller-Plesset energy on canonical HF orbitals, `src/qm/mp2.cpp`:
same-spin and opposite-spin parts from (ia|jb) pair by pair. `mp2`/`rmp2` on
RHF, `ump2` (or `mp2` with multiplicity > 1) on UHF; `romp2` for an open shell
is refused (no ROHF-based MP2). Single points only: there is no MP2 gradient, so
every runtype but `energy` is refused at parse time, and so are `scan`,
solvent, `dispersion d3bj`, `virtuals ivo`, `excited_states`, `polarizability`
and `raman` (`mp2_refusals` in `input.cpp`). The SCF runs to `conv_grad`
1e-8 at least, as the correlation energy is linear in the orbital error.

* `frozen_core true` (default): the noble-gas core of each atom, less the
  electrons an ECP replaces; ghost centres freeze nothing (Psi4's convention).
* `mp2_density_fitting auto` (default): RI-MP2 with the correlation-fitting set
  made for the orbital basis (`kRiSets` in `mp2.cpp`: cc-pVDZ, cc-pVTZ,
  aug-cc-pVDZ, def2-SVP, def2-TZVP and their `-RIFIT` sets, H-Kr; def2 H-Rn),
  exact four-centre integrals for any other basis (`mp2_integrals_note` says
  why). `true` makes a missing set an error, `false` always exact. Fitting is
  only in the MP2 step; the SCF follows `density_fitting` as before.
* Exact path: the in-memory `EriStore`, two half-transformations, (ov)^2 doubles
  for the transformed integrals; refused above 12 GB in all.
* Output: `method mp2`, `mp2 rmp2|ump2`, `mp2_frozen_core true|false <n>`,
  `mp2_density_fitting`, `mp2_integrals exact|fitted <set> <n>`,
  `mp2_correlated_occupied`, `mp2_virtual`, `mp2_seconds`, `energy_scf` (HF),
  `energy_total` (= MP2 total), and after the HF parts `energy_mp2_same_spin`,
  `energy_mp2_opposite_spin`, `energy_mp2_correlation`, `energy_mp2`. Orbitals,
  charges and dipole are those of the HF reference. `results.h5` gets the MP2
  total.
* Test: `qm_mp2` (Psi4 1.11 conventional and DF-MP2, water, methyl and OH
  UMP2, the HF dimer counterpoise set; all within 1e-10 Eh).

### Extra charge sets (`charges` keyword)

`charges loewdin chelpg mk` (any subset) adds charge sets to the output
(`begin charges <scheme>`, `src/qm/charges.cpp`); Mulliken is always printed.

* Loewdin: diagonal of S^1/2 P S^1/2 summed per atom.
* CHELPG: the potential from the nuclei and `int1e_rinv` at points on a cubic
  grid of 0.3 A, outside the CHELPG radii (H 1.45, C 1.50, N/O/F 1.70, Bondi
  elsewhere) and within 2.8 A of some atom; least squares with the total charge
  fixed by a Lagrange multiplier. Not rotation invariant, like any CHELPG.
* Merz-Kollman: points on the surfaces at 1.4, 1.6, 1.8, 2.0 times the MK radii
  (H 1.20, C/N 1.50, O 1.40, F 1.35, Bondi elsewhere), about one point per
  square Angstrom from a Fibonacci spiral, minus those inside another atom's
  scaled sphere; same fit.
* Against ORCA 6.1.1 (Loewdin, CHELPG), H2O, NH3, CO, HF at HF and
  B3LYP/6-31G*: Loewdin within 1e-5, CHELPG within 0.005 e
  (`tests/qm/charges_test.py`, ctest `qm_charges`).
* ECCE keys: LOEWDIN, ESPFIT (CHELPG, the key ORCA's CHELPG uses) and MKFIT.

### Restricted open shell (ROHF, ROKS)

One set of orbitals, doubly occupied core, singly occupied open shell. The
effective Fock matrix has core-core = (Fa+Fb)/2, open-open = virtual-virtual =
Fa, core-open = Fb, open-virtual = Fa, core-virtual = (Fa+Fb)/2. The energy
does not depend on the diagonal blocks, the orbital energies do. Against ORCA
6.1.1 (`ROHF`, `ROKS`) the energies agree to 1.5e-9 (HF) and 1.5e-6 (B3LYP),
the occupied orbital energies to 3e-5 and the lowest virtual to 1.6e-4; higher
virtuals differ by up to 1e-2 because ORCA's canonicalisation of the virtual
block is not documented and not Fa. The textbook alternative
(all diagonal blocks (Fa+Fb)/2) puts the singly occupied orbitals about
0.3 Eh higher than ORCA does for O2.

### Orbital order and the AO list

MOs are numbered from the core up, in the order of the eigenvalues of the
effective Fock matrix. AOs: atoms in input order; within an atom shells
sorted by angular momentum (stable), the order ECCE's basis storage uses;
spherical shells s; px,py,pz; then real harmonics m=-l..l (d: xy yz z2 xz
x2-y2), Cartesian shells in libcint order. `ao_labels` in the output gives
the ORCA-style label of every coefficient row.

## Gradients and geometry optimisation (stage 2)

`runtype gradient` adds the analytic nuclear gradient, `runtype optimize` moves
the nuclei to a minimum; `maxsteps N` (default 100 energy+gradient evaluations)
and `opt_conv normal|tight` (default normal) tune the latter.

* Gradient (`src/qm/gradient.cpp`, XC part in `xc.cpp`): libcint derivative
  integrals (`int1e_ipovlp`, `int1e_ipkin`, `int1e_iprinv` for the nuclear
  attraction of each nucleus with its operator-centre term, `int2e_ip1`), the
  energy-weighted density `1/2 sum_s (S^-1 F_s D_s + D_s F_s S^-1)` for the
  overlap term (also right for ROHF/ROKS), and the LDA/GGA terms of the XC
  energy on the grid. For RHF, UHF, ROHF and SVWN, PBE, B3LYP, PBE0 with
  restricted, unrestricted and restricted-open orbitals. The grid's points move
  with their atom and its Becke weights change with every distance; both are in
  the gradient (#1250), so it is the derivative of the printed energy on any
  grid, and the net force is zero. The net torque is not: the angular grids do
  not turn with the molecule, so the energy itself depends slightly on its
  orientation. The analytic Hessian moves the grid with the
  atoms too: held still, the grid's error near a nucleus (up to 0.2
  hartree/bohr^2 at copper) hides the force constant of a weak bond.
* Optimiser (`optimizer.cpp`): Cartesian BFGS, Lindh model Hessian
  (stretches, bends, torsions) as the start, rational function steps in the
  space with translation and rotation removed, trust radius 0.3 bohr (at most
  1.0), a step that raises the energy is retried shorter. Converged when the
  maximum and RMS gradient, the maximum and RMS of the next step and the last
  energy change are all below the thresholds: `normal` is ORCA's Opt
  (3e-4, 1e-4 hartree/bohr; 4e-3, 2e-3 bohr; 5e-6 hartree), `tight` is
  TightOpt (1e-4, 3e-5; 1e-3, 6e-4; 1e-6). No redundant internal coordinates,
  so a floppy molecule needs more steps than ORCA's.
* Output: one block per accepted geometry, written as soon as it is known:
  `opt_step N`, `energy_step E`, `scf_iterations N`, `scf_converged 1|0`,
  `opt_criteria ...`, `begin geometry`
  (index symbol x y z, angstrom), `begin gradient` (hartree/bohr). Then the
  usual output for the final geometry, plus `runtype`, `opt_converged` and
  `opt_evaluations`. A gradient run has the one block. ECCE turns the blocks
  into GEOMTRACE, TEVEC (the energy trace; TE is the final energy), EGRAD and
  EGRADVEC (`ecceqm.desc`).
* Tests: `tests/qm/gradient_test.py` (analytic gradient against central
  differences of the energy), `tests/qm/opt_test.py` (final energy, distances
  and angles against ORCA TightOpt, `opt_oracle.json`, made by
  `gen_opt_oracle.py`).

### Dummy atoms and constraints (#309)

* `X` in the geometry block is a dummy atom (Z = 0). `main.cpp` hands the SCF,
  gradient, charges and vibrations `Molecule::without_dummies()`; the
  optimiser and the output keep the full list, so atom numbers match ECCE's
  (`begin atoms`, `begin charges`, `begin geometry`, `begin gradient` carry the
  dummy, with charge 0 and gradient 0; `begin vibrations`/`normal_modes` and
  Molden list the real atoms only).
* `constraints ... end` (`bond`, `angle`, `torsion`, `fix`; 1-based, dummies
  counted; see help/src/ecce-qm-files.md). In `optimizer.cpp` the step is
  taken in the null space of the constraint gradients (plus translation and
  rotation when no atom is fixed) and the values are then restored by Newton
  iterations with minimum-norm corrections. A dummy atom no bond/angle/torsion
  names is fixed in space. Convergence uses the gradient projected on that
  space. `optfreq` with constraints is refused.
* Test: `tests/qm/constraint_test.py` (NH3 + X, X-N-H fixed at 100/110/120
  degrees, HF and B3LYP/6-31G* against NWChem zcoord; water bond and angle
  against ORCA `%geom Constraints`; agreement 1e-7 Eh and 1e-5 angstrom).

### Relaxed scan (#450)

* `scan ... end` with one line `bond|angle|torsion <atoms> <from> <to> <n>`
  (runtype optimize only). `main.cpp` loops `optimize_geometry` over the n
  values, adding the scanned coordinate to the constraints with that value; each
  point starts from the previous point's optimised geometry and, through
  `evaluate`, its converged orbitals. A point that does not converge is
  recorded `no` and the scan goes on; the exit status is 1 then.
* Output, after each point: `begin scan_geometry` (point, value, the atoms in
  the `begin geometry` layout), the whole `begin scan_table` rewritten
  (point, value, energy, converged; the unit in its header comment) and
  `progress scan point=k/n`. The final output is that of the last point.
  `ecceqm.desc` makes SCANGEOM of every `scan_geometry`, SCANCOORD and
  SCANENERGY of the last table, and the `scan` stage of the progress box.
* Each point's converged orbitals follow its `scan_geometry`, numbered as it:
  `begin point_orbitals <spin>  # point k` (index, energy, occupation; spin
  restricted, or alpha then beta) and `begin point_mo_coefficients <spin>`
  (the `mo_coefficients` layout). An IRC writes them after its `irc_geometry`
  blocks, in path order. `ecceqm.desc` makes PTORB/PTORBBETA and
  PTMO/PTMOBETA of them, one table per point; the orbital panels read the
  point selected in the Relaxed Scan / IRC Path panel from these.
  `ai.ecceqm` writes the block from the Builder's scan constraint (n steps
  of a given size are n+1 points, as for ORCA); one scanned coordinate only.
* A diatomic whose bond is held has no free coordinate: the optimiser then
  ends at the first evaluation (the model-Hessian step is skipped for an empty
  space).
* `guess_mix true` (unrestricted, na = nb): the alpha HOMO and LUMO of the
  start orbitals are rotated by 45 degrees, at the first point of a scan (later points keep the solution),
  so a spin-polarised solution is found where one exists (H2 beyond the
  Coulson-Fischer point) and the SCF returns to the closed-shell one where it
  does not. The Calculation Editor offers it as
  "Broken-symmetry singlet" (`ES.Theory.ECCEQM.BrokenSymmetry`, multiplicity 1 only).
* Tests: `tests/qm/scan_test.py` (relaxed scans against ORCA 6.1.1,
  `scan_oracle.json` from `gen_scan_oracle.py`: ethane H-C-C-H HF/STO-3G and
  B3LYP/6-31G*, H2 RHF and UHF), `scan_deck_test.py` (ai.ecceqm to deck to
  engine), the parser case `ecceqm-h2o2-scan` and
  `tests/apps/ecceqm_scan_panel_test.py` (Relaxed Scan panel).

### Transition-state search (#452)

* `runtype ts`: a first-order saddle point from the structure in the input,
  then the frequency run, in the form `optfreq` uses (analytic Hessian for
  RHF/UHF and RKS/UKS, finite differences otherwise; `numeric_hessian true`
  forces the latter). No constraints, no dummy atoms.
* The step is partitioned RFO: uphill along one Hessian mode, downhill along
  all others, capped by the trust radius. The Hessian is computed at the
  start; `ts_hessian_every n` recomputes it every n steps (default 1
  wherever the analytic Hessian applies, otherwise 0: Bofill updates only). The model is also recomputed whenever the updated Hessian has
  lost its last negative eigenvalue. The followed mode at the first step is
  the lowest, or the `ts_mode n` (n-th lowest, from 1), or the one that
  overlaps most with `ts_follow bond 1 2` (also `angle`, `torsion`; for
  instance the coordinate of the scan the start came from; the lowest mode is
  usually the better choice, since a scanned bond overlaps most with the
  symmetric stretch). Afterwards it is the mode with the largest overlap with
  the previous step's (the lowest if none overlaps by more than 0.5, or if
  that mode has positive curvature although the followed one has been negative
  and another still is). A step is at most 0.3 bohr long. A step
  whose energy change has the opposite sign to the model's is turned down and
  retried shorter (at most three times in a row). Convergence is the
  minimiser's (`opt_conv normal|tight`, `maxsteps`).
* Output as for an optimisation (`progress opt ...` is the Progress box's opt
  stage, GEOMTRACE, TE), then the frequency blocks. The run fails (exit 1,
  message on stderr) when the final frequencies do not show exactly one
  imaginary mode.
* The Calculation Editor offers it as the run type `Transition State
  (Opt-TS)`; the structure in the editor is the guess. For a
  search from reactant and product see the next section.
* Tests: `tests/qm/ts_test.py` (HCN to HNC against ORCA 6.1.1 `OptTS`,
  `ts_oracle.json` from `gen_ts_oracle.py`).

### Transition state from reactant and product (#1480)

* `runtype ts` with a `reactant ... end` and a `product ... end` block, lines
  and units as in `geometry`, the same atoms in the same order (else exit 2
  with the first atom that differs). `geometry` is then the optional guess.
* The product is laid on the reactant by a mass-weighted rotation, never a
  reflection. `ts_warning` names two like atoms whose exchange would shorten
  the way much, unless the exchange gives back the reactant itself (an
  inversion, Cl- + CH3Cl); nothing is renumbered. Only single pairs are tried, so a
  cyclic exchange of three hydrogens is not noticed.
* Without a guess: `ts_images` points (default 9, both ends included) from an
  image dependent pair potential (`tspath.cpp`), the energy of each at the
  level of the run from its own starting orbitals; the start is the top of the
  parabola through the highest point and its neighbours. Output: `progress
  path point=k/n`, the blocks `ts_path` and `ts_path_geometry`, `ts_start`.
* The images are laid on each other in every cycle of the relaxation: pair
  distances leave their orientation free, and an image that turns would
  otherwise count as progress along the path.
* Ends that are far apart (a complex 6 angstrom from closing) give a high top
  of the path, 138 kcal/mol for the Diels-Alder reaction whose barrier is 34;
  the search then walks down first. Ends closer to the reaction save steps.
* If the highest point is an end, or nothing rises above both ends, the run
  writes `ts_no_barrier`, says so on stderr and stops with exit 1.
* The first mode followed is the one along the path (`ts_mode` and `ts_follow`
  still go first); the rest is the search above. If it ends on a point with
  several imaginary modes, it steps off along those that are not the reaction
  and searches again, at most twice (`ts_restart`).
* At the end `ts_direction_overlap x` and either `ts_note the imaginary mode
  leads from reactant to product` (x at least 0.3) or a `ts_warning`. No IRC
  is run; the overlap is an indication, an IRC the proof.
* The Calculation Editor offers it as `Transition State (Two Ends)`: `ai.ecceqm`
  writes the calculation's structure as `reactant` and the staged
  `neb_product.xyz` and `neb_guess.xyz` as `product` and `geometry`.
* Tests: `qm_ts_path` (geometry only), `qm_ts_two_ends`; ten starts and the
  Diels-Alder reaction with `tests/qm/ts_two_ends_test.py ecce-qm --full`.

## Refining an ensemble (`refine_energy`, `refine_opt`, #1590)

One run re-ranks (`refine_energy`: a single point each) or re-optimises
(`refine_opt`) the members of an ensemble of one molecule, for the Conformers
panel after an ECCE-SE search. The input has an `ensemble` block, not
`geometry`: `member K [source_energy_kcal X]`, then that member's atom lines
(as `geometry`), more members, `end`. `refine_window` (kJ/mol) keeps the
members whose source energy is within it of the lowest. All other keywords
apply to every member; a runtype's own checks apply as for `energy` or
`optimize` (so MP2 takes `refine_energy` only).

`main.cpp` runs each member through `run_one` (the single-structure run) into a
buffer; only the lowest member's buffer, `results.h5`, Molden and orbital file
are kept, so the parser meets one set of energies and orbitals. A member that
throws or does not converge is reported as `refine_failed K reason` and
skipped (`ecce-qm` exits non-zero only if all fail; atoms closer than 0.1 bohr
count as failed). Output after the lowest member's: `begin conformer_table`
(`rank energy(hartree) relative(kJ/mol) relative(kcal/mol) mirror_images
population source_rank`, sorted by energy, Boltzmann at 298.15 K) and the
`begin conformer K relative_kcal X` blocks ECCE-SE writes (`scripts/parsers/
ecceqm.parse` reads them). `progress refine member=k/N` follows each member.
Test: `tests/qm/refine_test.py` (`qm_refine`).

## Frequencies, IR intensities, thermochemistry (stage 3)

`runtype frequency` computes the harmonic vibrations at the given geometry,
`runtype optfreq` optimises first (and does nothing more if the optimisation
did not converge). Further keywords: `hessian_step` (bohr, default 0.005),
`numeric_hessian` (`true` forces finite differences, which are also used, with a `hessian_note` line in the output, when the analytic Hessian cannot be made, for instance with no clear gap between occupied and empty orbitals, or fails the check that it does not change when the molecule is moved or turned; RHF/UHF and RKS/UKS with LDA, GGA or global-hybrid functionals are analytic by default, also `ECCE_QM_NUMERIC_HESSIAN` in the environment), `temperature` (K, 298.15), `pressure` (atm, 1), `symmetry_number` (default: worked out).

* Hessian (`vibration.cpp`): central differences of the analytic gradient over
  every Cartesian coordinate, step 0.005 bohr, so 6N gradient evaluations
  (`2 x 3N`). The same displaced calculations give the dipole derivatives.
  Every displaced SCF starts from the orbitals of the reference geometry and
  is converged to 1e-8 (orbital gradient) and 1e-11 hartree, tighter than an
  energy needs, so that the noise in the Hessian stays below 0.1 cm-1. The
  step is a compromise: smaller ones amplify the SCF noise, larger ones the
  cubic terms; 0.0025 and 0.005 agree to 0.05 cm-1 for water B3LYP, 0.02 is off by 0.8, and
  0.005 reproduces ORCA's analytic frequencies to 0.2-0.8 cm-1.
* Analysis: masses of the most abundant isotopes (hydrogen 1.00783, not
  deuterium or the average; elements up to Kr), mass-weighted Hessian,
  translations and rotations about the centre of mass projected out (3 for an
  atom, 5 for a linear molecule, else 6), the rest diagonalised. Frequencies
  in cm-1, imaginary ones negative. `transrot_residual` lists the smallest
  frequencies of the unprojected mass-weighted Hessian: translations come out
  below 1 cm-1 for HF and up to a few cm-1 for DFT, rotations a few to 20 cm-1
  because the gradient at a converged geometry is not exactly zero (the
  rotational term is proportional to it); `max_gradient` is printed too.
* IR intensity: with the Cartesian dipole derivative `dmu/dx` and the mode's
  Cartesian displacement `dx` (mass-weighted eigenvector over sqrt(m)),
  `I = N_A/(12 eps0 c^2) |dmu/dQ|^2` in km/mol (the integrated absorption
  coefficient, what ORCA and Gaussian print).
* Thermochemistry at `temperature`, `pressure`: ideal gas, rigid rotor,
  harmonic oscillator (no quasi-RRHO treatment of low modes; ORCA applies
  Grimme's by default, switch it off with `%freq QuasiRRHO false end` to
  compare). Translation Sackur-Tetrode; rotation with the rotational symmetry
  number sigma (linear `q = T/(sigma Theta)`, otherwise
  `q = sqrt(pi)/sigma T^1.5/sqrt(Theta_A Theta_B Theta_C)`); vibration over
  the real modes only (imaginary ones are left out); electronic `ln(2S+1)`
  from the multiplicity (spin only, no orbital degeneracy). Reported:
  `zero_point_energy` (the correction), `thermal_energy` (electronic energy +
  ZPE + thermal, ORCA's "total thermal energy"), `enthalpy` (+ kT),
  `entropy_ts` (T S) and `gibbs_energy` (H - T S), all in hartree, with the
  entropy parts in hartree/K. The symmetry number is the number of proper
  rotations that map the molecule onto itself (0.02 bohr tolerance), 2 for a
  linear molecule with an inversion centre; `symmetry_number N` overrides it.
  A DFT geometry that is a little distorted can still be found symmetric by
  ecce-qm where ORCA, with a tighter test, finds a subgroup (CH4 B3LYP: ORCA
  sigma 4, ecce-qm 12).
* Output: `vib_transrot`, `vib_imaginary`, `hessian_step`, `max_gradient`,
  `begin transrot_residual`, `begin vibrations` (every one of the 3N modes:
  index, frequency, IR intensity; the translations and rotations first with
  0, as in ORCA, so ECCE's VIBFREQ, VIBIR and VIB line up row by row),
  `begin normal_modes` (per mode the x y z of every atom, Cartesian
  displacements of unit length), then the thermochemistry keys above. With
  `--molden` the file also gets `[FREQ]`, `[FR-COORD]`, `[FR-NORM-COORD]`
  and `[INT]` for the real vibrations.
* Cost: `6N` gradient evaluations, each an SCF from the reference orbitals plus
  a gradient. Wall time, 6-31G*, default threads, on an 8-core machine that was
  shared with other jobs (load 4 to 16, so read them as a 4-core laptop; the
  frequency times of water and ethanol were measured on a quieter machine):

  | molecule (atoms, basis functions) | method | energy | optimisation | one gradient | frequencies |
  |---|---|---|---|---|---|
  | water (3, 18) | HF | 0.5 s | 1.6 s (5 steps) | 0.2 s | 4 s |
  | water (3, 18) | B3LYP | 1.2 s | 4.9 s (5) | 0.7 s | 19 s |
  | ethanol (9, 54) | B3LYP | | | | 247 s (quiet machine) |
  | benzene (12, 96) | HF | 3.0 s | 28 s (4) | 4.2 s | 604 s |
  | benzene (12, 96) | B3LYP | 19 s | 82 s (3) | 16 s | 1382 s |
  | cyclohexane (18, 108) | HF | 0.9 s | 33 s (6) | | 644 s |
  | cyclohexane (18, 108) | B3LYP | 18 s | 160 s (6) | 31 s | not run (about 6N x 40 s) |

  Frequency time grows as `N^2 x nbf` (grid and integrals per gradient times
  `6N` gradients): about `0.06 N^2 nbf` seconds for DFT on 8 idle cores and a
  third of that for HF. A pointer for a student laptop (about half that
  machine): warn before a frequency run when `N^2 x nbf` exceeds 5000 for DFT
  (ethanol B3LYP is 4400, 4 minutes; benzene B3LYP 13800, 13 to 23 minutes) or
  15000 for HF, and before any run beyond 25 atoms or 150 basis functions (the
  integrals are held in memory: about 170 MB at 114 functions, 4 GB at 250).
  The table is the basis for those numbers; the program itself enforces
  nothing, but ECCE's Launcher shows the warning before Launch ("Launch
  anyway" or Cancel), with the time as the 8-core figure to twice that.
* Tests: `qm_unit` (model Hessians, symmetry numbers, Sackur-Tetrode),
  `tests/qm/freq_test.py` (frequencies, IR intensities, ZPE and the thermal
  quantities against ORCA 6.1.1 at ORCA's own TightOpt geometry,
  `freq_oracle.json`, made by `gen_freq_oracle.py`; triplet O2 restricted
  open-shell against the curvature of its own energies, since ORCA has no
  ROHF Hessian).

## Polarisability and Raman activities (#248, stages 1 and 2)

`polarizability true` (any run type) adds the static dipole polarisability of
the final geometry; `raman true` (`frequency`, `optfreq`) adds Raman
activities and depolarisation ratios. `field_step` (a.u., default 0.001).

* Field (`scf.cpp`, `polar.cpp`): `ScfOptions::field` adds `F.r` to the core
  Hamiltonian (electron energy +F.r, dipole integrals about the coordinate
  origin, the same origin as the printed dipole). `static_polarizability`
  runs six SCFs, +-F along x, y, z, started from the field-free orbitals and
  converged to 1e-8 / 1e-11 like the displaced points of a frequency run;
  `alpha_ij = [mu_i(+F e_j) - mu_i(-F e_j)] / 2F`, symmetrised. Works for RHF,
  UHF, ROHF and every functional (the XC potential is the ordinary one, only the
  density changes). The central difference removes the hyperpolarisability
  term; the remaining error is of order gamma F^2 / 6 (about 1e-4 bohr^3 for
  water).
* Raman (`vibration.cpp`): `finite_difference_derivatives` also differences
  `PointEval::alpha` at the 6N displaced geometries; `analyse_vibrations`
  projects d(alpha)/dx on each mode's `q/sqrt(m)` (bohr^2/sqrt(amu), then
  angstrom^2/sqrt(amu)) and forms a' (mean) and g' (anisotropy, symmetrised
  tensor): S = 45 a'^2 + 7 g'^2 in angstrom^4/amu, depolarisation ratio
  3 g'^2 / (45 a'^2 + 4 g'^2), ORCA's definitions. Cost: seven SCFs per
  displaced geometry instead of one SCF and a gradient (water B3LYP/6-31G*,
  quiet 8-core machine: 4.7 s frequencies, 30 s with Raman).
* Output: `polarizability_isotropic`, `polarizability_anisotropy`,
  `begin polarizability` (3x3, bohr^3), and `begin raman` (index, activity,
  depolarisation, all 3N rows like `vibrations`, translations and rotations 0).
  `ecceqm.desc` reads them into POLARIZ (XX XY XZ YY YZ ZZ, the ellipsoid in
  the Builder), VIBRAM and VIBRAMDEPOL.
* ECCE: Runtype Details (`ecceqmruntype.py`, Vibration and GeoVib) has a
  "Raman activities" tick, `ES.Runtype.Vibration.UseRaman`, which
  `ai.ecceqm` writes as `raman true`; `verifyinput` knows the keywords; the
  Launcher's size warning counts Raman as seven times the frequency run.
* Tests: `tests/qm/raman_test.py` (ctest `qm_raman_quick`, `qm_raman`) against
  `polar_oracle.json` (ORCA 6.1.1 `%elprop Polar 1`, and NWChem 7.2.3 response
  module) and `raman_oracle.json` (ORCA Freq at HF, NumFreq at B3LYP), made by
  `gen_raman_oracle.py`; `qm_raman_deck` for the deck. Measured: polarisability
  within 9e-4 bohr^3 of ORCA (CO B3LYP; the others 3e-4 or better) and 1e-4 of
  NWChem; activities of water, ammonia and methane within 9e-4 relative,
  depolarisation within 2e-4. Degenerate modes are compared as groups (the
  split inside a degenerate set is arbitrary). NWChem's `task scf raman` stops
  in its response driver on these inputs, so Raman has no NWChem reference.
  O2 UHF polarisability agrees with ORCA to 1e-4 bohr^3; ORCA has no ROHF one.

## Excited states (#454)

`excited_states N` with `excited_spin singlet|triplet|both`: the lowest roots
of the single-excitation matrix A, CIS for HF and TDA for DFT, all
electrons.

* `excited.cpp`: block Davidson from max(3N, N + 12) unit vectors, whole
  degenerate sets, because a state of a symmetry no start vector has is never
  found; residual norm 1e-5.
* The exchange takes W C^T alone, not the symmetrised density of the CPHF
  equations (that would give A + B). Stored integrals: K of the symmetric and
  the antisymmetric part (`EriStore::jk_mixed`). Fitted: directly from the
  half-transformed three-index integrals.
* Range separation: the same K once more from the integrals over erf(omega r)/r
  (`long_range_store`, two sets in memory), times `lr` of the functional.
* `XcIntegrator::kernel` as in the CPKS equations, on the same small grid
  (50 x 194; wB97X 60 x 434, its states move by up to 2.8e-4 Eh on the smaller
  one). A triplet calls it with two spins and opposite densities.
* `excited_method full`: X + Y and X - Y from (A + B)(A - B), both expanded in
  one trial space (Stratmann, Scuseria and Frisch 1998); a residual of each per
  state and step. A or B not positive in that space means an unstable reference:
  a note, no states of that spin.
* Open shells: the reference must be unrestricted; a vector holds the alpha pairs,
  then the beta pairs, and the states are the lowest of both spins together.
  <S^2> is exact for CIS and TDA (`spin_squared`), not given for the full equations.
* Not done: gradients, solvent, a restricted open-shell reference.
* Tests: `tests/qm/excited` (ctest `qm_excited`), numbers in its README.

## Output format (version 1)

Line oriented text, key value pairs, then blocks
(`begin NAME` ... `end NAME`). Keys: `format_version program title method
reference basis spherical grid charge multiplicity nbf nalpha nbeta converged
iterations energy_scf energy_total energy_nuclear energy_one_electron energy_coulomb
energy_exchange_hf energy_xc grid_electrons energy_mp2_same_spin energy_mp2_opposite_spin
energy_mp2_correlation energy_mp2 mp2* s_squared dipole_au dipole_debye
wall_seconds threads`. Blocks: `atoms` (index symbol Z x y z[angstrom] mulliken),
`ao_labels` (index label), `orbitals SPIN` (index energy occupation; SPIN is
`restricted` with total occupation 0/1/2, or `alpha` and `beta`),
`mo_coefficients SPIN` (one line per MO: index then nbf coefficients).
With `trace true` (off by default) a block `scf_trace` of the last SCF: per step
the energy terms, whose sum is the total, the change and the largest orbital
gradient; the energies and occupations of up to five occupied and four empty
orbitals next to the gap. The energy is that of the density the step began with,
the orbitals are those its Fock matrix gives. `results.h5` holds the same as
`tensors/scf_step_energy`, `scf_step_orbital_energy` (all orbitals) and, up to
30 basis functions, `scf_step_orbital` (step, orbital, function), with `_beta`
for the second spin. If the SCF was started again, only the start that was kept
is there. Test: `tests/qm/scf_trace_test.py`.
The file ends with `end_of_output`.
Lines starting `progress ` are for ECCE's job monitor (the Organizer's
Progress box, #284), written and flushed as the run goes:
`progress scf cycle=N energy=E dE=x/target grad=g/target [converged=yes|no]`,
`progress opt step=N energy=E maxgrad=a/t rmsgrad=a/t maxstep=a/t
rmsstep=a/t [dE=a/t]` and `progress opt step=N converged=yes|no` at the end,
`progress path point=k/n` for the path of a two-ended TS search,
`progress freq point=k/n` and finally `progress freq point=n/n done=yes
real=R imaginary=I zpe=Z`. ECCE reads MO coefficients from a code's
output text (`scripts/parsers/orca.mo` for ORCA); stage 4 adds a parser for this
format. The Molden file (`--molden`) uses the 5D 7F 9G convention and was
checked against Multiwfn 2026.9.20 (density and orbital values at a point,
including signs).

## Verification

`tests/qm/oracle.json` holds, for 67 cases, the energies and orbital energies
printed by ORCA 6.1.1 (program, version and keywords recorded per case), and
NWChem 7.2.3 energies for 22 of them (spherical basis, xfine grid, B3LYP written
out with VWN5). `tests/qm/gen_oracle.py` regenerates them.
`tests/qm/run_tests.py` runs `ecce-qm` and compares; tolerances are in its
header. `qm_unit` checks the Lebedev rules against analytic integrals and the
AO values (used for DFT) against libcint's overlap matrix by quadrature.

PBE differs between programs: for water def2-SVP libxc gives -76.272001, NWChem
agrees to 2e-8, ORCA gives -76.272015. The difference
to ORCA grows with the number of electrons (1.4e-5 for water, 5.5e-5 for
benzene); the tests therefore hold ORCA's PBE and PBE0 to 1e-4 and NWChem's to
1e-6.

## In ECCE: the code ECCE-QM

The engine is registered as the code **ECCE-QM** (`data/client/cap/
ECCE-QM.edml`; the wiring is listed in `docs/claude/codereg/
ecce-qm-is-a-bundled-code.md`). A student chooses New ECCE-QM Calculation in the
Organizer; the Calculation Editor offers

* theory: DFT (the default) or HF, and for DFT the functional SVWN, PBE,
  B3LYP (default) or PBE0 in Theory Details, which also has one tick for
  unrestricted orbitals (UHF/UKS; open shells are otherwise restricted
  open-shell, ROHF/ROKS);
* run type: Energy, Gradient, Geometry (optimisation, the geometry trace and
  energy plot appear as for any other code), Vibration (frequencies, IR
  intensities, normal modes and thermochemistry at the given geometry) or
  GeoVib (optimisation, then the same);
* basis set: STO-3G, 3-21G, 6-31G* (default), cc-pVDZ or def2-SVP from the
  Basis Set menu (the Basis Set Tool is not used); an element a basis does not
  cover is named before
  launch;
* charge and multiplicity as for any code.

The job runs on `localhost` with no registration, no server and no queue, in
local-data mode and with a data server alike; `ecce-qm` is `$ECCE_HOME/bin/
ecce-qm` (`ECCE_ECCEQM` or an `ecce-qm:` line in CONFIG.<machine> replaces it).
The deck is written by `scripts/parsers/ai.ecceqm`; the basis set is always
written out in a `basis_data` block (`shell <El> <S|P|D|F|G>` then one
`exponent coefficient` row per primitive) so the run needs no library. The
output is parsed by `ecceqm.desc`/`ecceqm.parse`: total and component energies,
orbital energies and occupations, MO coefficients, Mulliken charges, dipole,
S**2. The MO correlation diagram is not offered for this code
(`<SupportsMODiagram>false</SupportsMODiagram>`, a flag any code can set);
orbital lists, energies and orbital pictures are.

Tests: `tests/parsers` (fixtures and goldens), `tests/basis`, `tests/dialogs`,
`ctest -R launch_ecceqm` (water and triplet O2 through Launch in a local data
folder, energies against `tests/qm/oracle.json`, every orbital's c.S.c = 1 from
ECCE's own stored basis, so trace(P S) is the electron count).
