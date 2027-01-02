# ECCE-QM

ECCE-QM is the quantum chemistry program that comes with ECCE. It does
Hartree-Fock, density functional and MP2 calculations on small molecules, on the
computer you are sitting at, with nothing to install and nothing to register:
choose **File > New > ECCE-QM Calculation...** in the Organizer, build or import a
molecule, and launch. It is meant for teaching and for quick looks at molecules
of up to a few tens of atoms. For larger systems, other basis sets,
correlated methods beyond MP2 or anything that must run for hours, use
one of the other codes ECCE sets up (ORCA, Gaussian, NWChem, MOPAC).

ECCE-QM is part of ECCE and is maintained with it, so a problem with it is a
problem to report to ECCE (see the end of this page). The text of its input
and output files is described in [ECCE-QM input and output
files](ecce-qm-files.md).

## Methods

| Choice | Offered |
|---|---|
| Hartree-Fock | restricted (RHF), unrestricted (UHF), restricted open shell (ROHF) |
| MP2 | second-order Moller-Plesset energy on a Hartree-Fock reference: restricted (RMP2) or unrestricted (UMP2); single-point energies only |
| Density functional | SVWN (Slater exchange with VWN5 correlation, the local density approximation), PBE, the meta-GGAs r²SCAN and TPSS, B3LYP, PBE0, the meta-hybrid TPSSh, and the range-separated CAM-B3LYP, wB97X and LC-wPBE, each restricted, unrestricted (UKS) or restricted open shell (ROKS) |

In the Calculation Editor, **Theory** selects HF, DFT or MP2, and **Theory Details**
selects the functional and, under **Open shells**, whether the orbitals are
**Restricted** (the default: RHF/RKS for a singlet, ROHF/ROKS for an open
shell) or **Unrestricted** (UHF/UKS). A singlet is restricted by default, and
unrestricted can be chosen; an unrestricted singlet usually falls back to the
restricted solution unless it starts from broken symmetry (the
**Broken-symmetry singlet** box, below). ECCE keeps the choice that is stored.
A range-separated functional
is worth it for charge-transfer excitations, anions and long chains; it has no
density fitting or D3(BJ) in ECCE-QM, and needs twice the memory.

r²SCAN and TPSS are **meta-GGAs**: besides the density and its gradient they
use the kinetic-energy density, and they have no exact exchange. TPSSh is a
**meta-hybrid** with 10 % exact exchange. Energies, gradients, optimisations
and scans work, with D3(BJ) and density fitting as for the other functionals.
Frequencies come from finite differences of the gradient (6N SCF and gradient
runs for N atoms), so they take longer than the analytic frequencies of SVWN,
PBE, B3LYP and PBE0. Excited states are not offered for them. Their energies
need a finer radial grid than the other functionals, so ECCE-QM integrates them on
150 radial points instead of 99; r²SCAN is then within 1e-7 hartree of a converged
grid. A new calculation starts as B3LYP.

B3LYP here uses the VWN5 form of the local correlation, as ORCA does. A B3LYP
built on the VWN3 form gives energies about a millihartree different from the
same functional name. The density functionals are evaluated on a numerical integration
grid of 99 radial and 590 angular points per atom. The functionals themselves come from the Libxc library.

## Basis sets

Chosen from the **Basis Set** menu of the Calculation Editor, in four
groups: minimal (STO-3G); Pople (3-21G, 6-31G, 6-31G*, 6-31+G*, 6-311G*);
Dunning (cc-pVDZ, aug-cc-pVDZ, cc-pVTZ); Karlsruhe (def2-SVP, def2-TZVP). A new calculation starts with 6-31G*. The
**Basis Set** button opens the editor's basis panel, which offers every
basis set in ECCE's library, as for the other codes. Spherical d and f functions are used throughout. An element that a basis set does not cover is named before the job is
launched.

ECCE-QM uses the non-relativistic Hamiltonian. Basis sets contracted for a
relativistic one (x2c-SVPall, x2c-TZVPall, SARC-ZORA, SARC-DKH, the -DK and
-DKH sets) give wrong bond lengths and energies with it, so the
Input Checker marks such a set as a problem and the job is not launched.
Use them with a code that has that Hamiltonian, such as ORCA.

Elements beyond krypton need a basis set with an effective core potential
(ECP), for example def2-SVP or def2-TZVP: a formula takes the place of the
inner electrons (28 of the 53 in iodine), and only the outer ones are
calculated. The potential comes with the basis set and is written into the
input. All run types work with core potentials: energies, geometry
optimisations, scans, frequencies with thermochemistry, transition states,
reaction paths and Raman intensities. Frequencies use analytic second
derivatives, as for lighter elements. A total energy with a core potential cannot be compared with one
where all electrons are calculated.

Harmonic wavenumbers in cm⁻¹, each at the geometry optimised with the same
method and basis set. The measured values are the harmonic constants ωₑ of
Huber and Herzberg, as listed in the NIST Chemistry WebBook.

| Molecule | Basis set | HF | B3LYP | PBE | Measured |
|---|---|---|---|---|---|
| HI | def2-SVP | 2461 | 2287 | 2250 | 2309 |
| HI | def2-TZVP | 2457 | 2298 | 2257 | 2309 |
| I₂ | def2-SVP | 228 | 206 | 207 | 214.5 |
| I₂ | def2-TZVP | 234 | 211 | 212 | 214.5 |
| AgCl | def2-SVP | 327 | 336 | 337 | 343.5 |
| AgCl | def2-TZVP | 308 | 324 | 329 | 343.5 |
| AuH | def2-SVP | 2088 | 2224 | 2248 | 2305 |
| AuH | def2-TZVP | 2093 | 2209 | 2232 | 2305 |

B3LYP and PBE lie 0.5 to 6 % below the measured values; Hartree-Fock lies up
to 10 % above or below them. The larger basis set brings HI and I₂ closer to
the measured values with B3LYP and PBE, but not AgCl and AuH.

Not available for elements beyond krypton: density fitting (the auxiliary
basis sets end at Kr), the implicit solvent (no cavity radii), and the
lanthanides Ce to Lu and the elements after Rn (def2-SVP and def2-TZVP in
ECCE's library do not contain them). Spin-orbit coupling is not included.

## Run types

| Run type | What it does |
|---|---|
| Energy | the energy, orbitals and charges at the given geometry |
| Gradient | the same, plus the analytic force on each atom |
| Geometry | optimises the geometry to a minimum; the steps appear in the geometry trace and the energy plot as for any other code |
| Vibration | harmonic frequencies, IR intensities, normal modes and thermochemistry at the given geometry |
| GeoVib | a geometry optimisation followed by a vibration calculation at the result |
| Transition State (Opt-TS) | searches for a first-order saddle point from one starting structure (eigenvector following on an exact starting Hessian), then computes the frequencies there: a transition state has exactly one imaginary frequency |
| Transition State (Two Ends) | searches for the transition state between a reactant and a product, then computes the frequencies there; see [Transition state from reactant and product](#transition-state-from-reactant-and-product) |
| IRC | follows the reaction path down from a transition state in both directions; **Properties > IRC Path** plots the energy against the reaction coordinate, and a click on a point shows its structure |
| Refine Ensemble (Energy) | computes the energy of every structure of an ensemble (from a conformer search, protonation sites or tautomers) and ranks them anew; the structures are those of the stored ensemble. Make the calculation with **Follow-up Calculations > Refine Ensemble with ECCE-QM...** in the right-click menu of the conformer, protomer or tautomer search; it opens in the Calculation Editor, where you choose the theory and basis. **Runtype Details...** has an **Energy window** that leaves out structures far above the lowest one (empty: all) |
| Refine Ensemble (Geometry) | optimises every structure of the ensemble and ranks the results, with the same energy window |

If the SCF stops before it has converged, raise **Max. SCF iterations** in
**Theory Details** (150 unless you change it). If a geometry optimisation or a
transition-state search runs out of steps, raise **Max. geometry steps** in
**Runtype Details** (100; in a relaxed scan the limit holds for each point), or
start a new calculation from the last geometry. For an IRC, **Max points per
direction** is 0 (automatic): each direction runs until it reaches a minimum, at
most (5 + number of atoms) bohr·√amu; where the gradient is already small but
the energy still falls slowly (a soft torsion), the rest is a geometry
optimisation and its minimum is the last point. A number sets the ceiling
instead and the path is followed step by step all the way.

The **Runtype Details** of a Transition State (Opt-TS) search have three
settings for a hard start, such as a point from a relaxed scan:

* **Start along mode n**: the vibrational mode, counted from the lowest, that
  the first step climbs along. 0 takes the lowest, which is right when the
  starting structure is near the saddle point. Later steps follow the mode
  that looks most like the previous one.
* **Start along the mode that moves**: a bond, angle or torsion written as
  `bond 1 2`, `angle 1 2 3` or `torsion 1 2 3 4` (atom numbers as in the
  Builder). The first step climbs along the mode that overlaps most with it.
  Empty means not used. A scanned bond can overlap most with a mode
  that is not the reaction mode, so leave this empty unless the default
  search fails.
* **New Hessian every n steps**: how often the second derivatives are
  computed again. 0 is automatic: every step where the Hessian is analytic
  and cheap (Hartree-Fock and the LDA, GGA and global-hybrid functionals,
  restricted closed shell or unrestricted, also with a solvent or D3), and
  otherwise at the start and whenever the updated Hessian no longer has a
  negative curvature. A finite-difference Hessian costs two gradient
  calculations per coordinate.

The optimiser stops under the same thresholds as ORCA's default optimisation.
The vibration calculation takes the second derivatives analytically for
Hartree-Fock and the LDA, GGA and global-hybrid functionals (restricted closed
shell or unrestricted, also with a solvent or D3(BJ)) and otherwise from finite
differences of the analytic forces. Either way it is only meaningful at a
stationary point of the same method and basis set: run **GeoVib**, or optimise first. Thermochemistry
is for an ideal gas at 298.15 K and 1 atm in the rigid-rotor, harmonic
oscillator approximation; the symmetry number is found from the geometry.

A **relaxed scan** of a bond, angle or torsion is a Geometry run with a scan
set in Geometry Constraints: each point is optimised with the scanned
coordinate held fixed, and **Properties > Relaxed Scan** plots the energy
against the coordinate. **Show** switches between the graph (the default)
and the table of points; the playback buttons and **New calculation from this
point** work in both. See [Constraints and dummy atoms](constraints-and-dummy-atoms.md).
ECCE-QM stores the orbitals of every scan point and every IRC point, so the
**MOs**, **MO Diagram**, **Density Map** and **Density Profile** panels show
the orbitals and density of the point selected in the **Relaxed Scan** or
**IRC Path** panel, together with that point's structure. Until a point is
selected they show the last computed point. ORCA prints the orbitals of an
IRC once, at the TS: with the TS point selected in the **IRC Path** panel
the orbital panels show them, and for every other point a note says that ORCA
gives no orbitals there. For the other codes these panels always show the
last computed point. Charges, dipole moment and the other results of one
structure name their point in the first line of the panel; see
[Which point the other panels describe](constraints-and-dummy-atoms.md#which-point-the-other-panels-describe).
Tick **Show MO while playing** under the IRC playback buttons (off by
default) to watch an orbital change along the path: select an orbital in the
**MOs** panel, then play or step. On every new point the panel shows the
orbital of that point that overlaps most with the one shown on the previous
point, so it is followed by its character, not by its number; an open
**Density Map** or **Density Profile** follows it too. Clicking a point, and
playback with the box unticked, only change the geometry. If the surface of a
point takes longer to draw than the delay between points, the points in
between are skipped and the newest surface is drawn. The box is greyed out
when the calculation kept only the final orbitals (see **Store orbitals at
every point** below): there is then no orbital to follow from point to point.
**Runtype Details** has **Store orbitals at every point** for Geometry
(relaxed scan) and IRC runs. It is ticked by default. Unticked, the output
keeps the energies and structures of the points and the orbitals of the final
structure, but not the orbitals of each point, which makes the stored
calculation much smaller (about 17 MB less for an IRC of 20 atoms); the orbital
panels then show the last point only. In an input file the keyword is
`point_orbitals no`.

### Transition state from reactant and product

Use **Transition State (Two Ends)** when you know what reacts and what is
formed, but have no good starting structure for the transition state. With a
structure already close to it, from a relaxed scan for example,
**Transition State (Opt-TS)** is the shorter way.

1. Optimise the reactant and the product, each as its own calculation, with
   the method and basis set you will use for the search.
2. Make a new ECCE-QM calculation and leave it without a structure. Click
   **TS Search** under the Builder button and choose the **Reactant**, the
   **Product** and, if you have one, a **TS guess**.
3. Choose the run type **Transition State (Two Ends)** and launch.

In a workflow, a [join](workflows.md#joining-steps) of the two calculations
makes the same step.

**The same atoms in the same order.** Atom 1 of the reactant must be atom 1 of
the product, and so on, because the search moves each atom from its place in
the one to its place in the other. ECCE matches the atoms of the picked
calculations and renumbers the product and the guess where needed; **Show
mapping** lists the result. Check it when like atoms, such as the hydrogens of
a methyl group, could change places: a wrong pair gives another reaction. It
is safest to build the product by editing a copy of the reactant.

**Without a guess**, ECCE-QM lays a path of structures between the two ends,
computes the energy of each and starts the search from the highest point. The
Progress box counts them as **Reaction path**. **Points on the path** in
**Runtype Details** sets how many there are, both ends included (9 unless you
change it). **With a guess**, no path is computed and the search starts from
the guess. Two separate molecules should be placed near each other, as they
meet in the reaction: far apart, the top of the path is a poor start and the
search takes many more steps.

**"No barrier on the path"** means that no point between the ends is higher in
energy than both of them, so there is nothing to start from, and the
calculation ends as Unsuccessful. Either the reaction has no barrier at this
level of theory, or one of the ends is not a minimum at this level, or the
path missed the barrier. Optimise both ends at the level of the search, then
try more points or give a TS guess.

When the search is done, the Progress box says whether the imaginary mode
leads from the reactant to the product. If it does not, the transition state
may belong to another reaction. Even when it does, only an IRC run from the
transition state proves which two minima it joins.

**Theory Details** has **Virtual orbitals:** Canonical or Improved (IVO).
Improved virtual orbitals (Hartree-Fock only) are computed in the field of the
other electrons with one electron removed from the HOMO, so they look like the
orbitals an excited electron occupies (3s and 3p of neon, for example) rather
than the diffuse canonical virtuals. The MOs panel says when the virtual
orbitals are IVO.

Orbitals of equal energy, such as the three t₂ orbitals of methane or the π
pairs of benzene, are lined up with the symmetry axes of the molecule; this
changes only how they look, not the energy or the density.

**Runtype Details** has a **Localised orbitals** tick box for every run type.
It is ticked by default; unticked, the calculation does not localise the
orbitals and the MOs panel has no **Localised MO** entry.

**Theory Details** has a **D3(BJ)** tick box under **Dispersion correction**:
Grimme's D3 dispersion correction with Becke-Johnson damping, for
Hartree-Fock, PBE, r²SCAN, TPSS, B3LYP, PBE0 and TPSSh (there are no D3(BJ) parameters for SVWN,
so the box is greyed out for it). The dispersion energy is added to the total
energy and its gradient to the forces, so optimisations, scans, transition
states and frequencies all include it; it is listed as **Dispersion
Correction** among the components of the energy. Only the two-body (C6 and
C8) terms are included, without the three-body term, as in ORCA's D3BJ.
Frequencies with D3(BJ) keep the analytic Hessian where the method has one;
the dispersion part of it comes from differences of the dispersion forces,
which needs no further SCF. The damping parameters
are those of the original paper; the reference C6 coefficients come from the
simple-dftd3 project.

The implicit solvent (**Solvent** in **Theory Details**) works for every run
type except Raman intensities. With a solvent set and Raman ticked, the notes
line above the log in the Calculation Editor says so, and Launch asks before it
starts the job; **Launch anyway** is the default answer. Frequencies in a
solvent are those of the solvated molecule: the second derivatives include
the reaction field's response to the moving electrons and the cavity moving
with the atoms, and are analytic wherever the method has an analytic Hessian.

For Vibration and GeoVib, **Runtype Details** has a **Raman activities** tick
box. It adds the Raman activity and the depolarization ratio of every mode,
shown in the vibration panel and the Raman pane of the spectrum viewer, and the
static polarizability of the molecule, drawn as an ellipsoid in the Viewer.
The polarizability is worked out with a small electric field applied in the
three directions, at the given geometry and at every geometry the frequency
calculation displaces, so the calculation takes about seven times as long as
the frequencies alone. **Open in window** in the vibration panel shows the
spectrum in a window of its own, so the IR and Raman spectra can be seen side
by side.

## When the SCF has two solutions

A calculation can converge to a solution that is not the lowest one, mostly
where the gap between the occupied and the empty orbitals is small: twisted
double bonds, stretched bonds, C2, some radicals and transition metals. When
the gap is below 0.40 hartree (Hartree-Fock), 0.05 (SVWN, PBE), 0.11 (B3LYP),
0.125 (PBE0), 0.245 (CAM-B3LYP) or 0.35 (wB97X, LC-wPBE), ECCE-QM therefore runs the SCF a second time from changed
orbitals and keeps the solution with the lower energy. Most molecules have a
wider gap and lose no time.

The output then has a line `second_start`. It says either that no lower
solution was found, or how much lower the one is that was kept; in that case
the run log has the same note. The Progress box shows the extra cycles.

**A single atom** is treated on its own. ECCE-QM tries every way to fill the
outer shell (for a transition metal 3d and 4s together), keeps the lowest and
writes it as `atom_configuration`, for example `1s2 2s2 2p6 3s2 3p6 3d2 4s2`.
The multiplicity is yours to set: for bond and atomisation energies use that of
the ground state (O 3, N 4, C 3, Ti 3, Cr 7). With PBE, 3d and 4s can mix in
one orbital; ECCE-QM tries that too.

- The second run is made for the first geometry only. An optimisation, scan,
  reaction path or frequency calculation stays on the solution found there.
  For a scan that starts at an ordinary bond length and stretches it, that need
  not be the lowest solution at the far end.
- A calculation that starts from the orbitals of another one keeps their
  solution. That is also the way to stay on a higher one on purpose.
- A closed-shell calculation stays closed shell.
- This is a check with one pair of orbitals, not a proof that no lower solution
  exists. A closed-shell calculation of a molecule with fully stretched bonds
  has several; use an unrestricted one there.

## Broken-symmetry singlets

A closed-shell calculation puts every electron pair in one orbital. That is
wrong for a **stretched bond**, a **diradical** (twisted ethylene, ozone,
some carbenes) and **two coupled spins** on separate centres: there the energy
comes out too high. For a singlet, tick **Broken-symmetry singlet** under
**Open shells** in **Theory Details** (the box is shown for multiplicity 1
only). ECCE-QM then also looks for an unrestricted solution in which the alpha
and beta electrons occupy different orbitals, and keeps it if its energy is
lower. If none is lower, the closed-shell result is kept and the output says so
(`broken_symmetry`). Ticking the box chooses **Unrestricted**, because the
search needs unrestricted orbitals; choosing **Restricted** unticks it.

- **<S2>** (shown as `s_squared`; the ideal value is `s_squared_ideal`, 0 for a
  singlet) tells which one you got. 0 means closed shell. About 1 means a
  diradical: one alpha and one beta electron on different centres. Between 0 and 1,
  the bond is only partly broken.
- **The energy is not that of a pure singlet.** The solution is a mixture of
  singlet and triplet (for <S2> = 1, half of each). Its energy lies between
  the pure singlet and the triplet, so it is a good estimate for a
  stretched bond and a rough one for a diradical.
- **Coupling between the spins** can be estimated with Yamaguchi's formula,
  J = (E_BS - E_T) / (<S2>_T - <S2>_BS). E_BS and <S2>_BS are the energy and <S2>
  of the broken-symmetry singlet, E_T and <S2>_T those of the triplet at the same
  geometry. J in hartree is negative when the singlet lies lower. Treat it as a
  hint, never as the only proof.
- An optimisation, a frequency calculation and a reaction path keep the solution
  they began with. The output says if a lower one exists where an optimisation
  ends. In a scan every point looks again, so the curve of a bond that is pulled
  apart changes from closed shell to broken symmetry where the bond breaks.

**What it cannot do.** It mixes one pair of orbitals, HOMO and LUMO: one
broken pair only. Several unpaired electrons on each centre (Fe2 and other
metal pairs) are not covered, and you cannot say which atom carries which spin.

## MP2

**Theory > MP2** computes the second-order Moller-Plesset energy: the
Hartree-Fock energy plus a correlation correction that describes how the
electrons avoid each other, which Hartree-Fock treats only on average. It is
the simplest correlated method and, unlike Hartree-Fock, describes the dispersion
(van der Waals) attraction, so it is used for
weak interactions, for the energy differences between conformers and for
checking a DFT result. The energy of the run is the MP2 total; the
Hartree-Fock energy, the correlation energy and its same-spin and
opposite-spin parts are listed as well. The orbitals, charges and dipole shown
are those of the Hartree-Fock reference.

A closed-shell molecule gives restricted MP2 (RMP2), an open-shell one
unrestricted MP2 (UMP2) on UHF orbitals; there is no restricted open-shell
MP2, so the restricted/unrestricted choice is greyed out. **Theory Details**
has two settings under **MP2**:

- **Correlate all electrons** is off by default, which freezes the core: the
  electrons of the noble-gas shell below the valence shell (1s for
  Li to Ne, up to 2p for Na to Ar, up to 3p for K to Kr) are left uncorrelated, as is usual, and
  electrons replaced by an effective core potential are not counted. Correlate
  all electrons when the basis set has functions for core correlation.
- **Density-fitted MP2** is on by default. The four-index integrals of the MP2
  step are then expanded in an auxiliary basis (RI-MP2), which is much faster
  and changes the energy by a few microhartree. ECCE-QM has fitting sets for
  cc-pVDZ, cc-pVTZ, aug-cc-pVDZ, def2-SVP and def2-TZVP; with any other
  basis set it uses the exact integrals and says so in the output. Untick it to
  use the exact integrals always.

MP2 gives single-point energies only, so the run type is Energy. To get an MP2
energy at an optimised geometry, optimise with Hartree-Fock or DFT first and
then run MP2 on that structure. The cost grows as about N⁵ with the number of
basis functions N, against N⁴ or less for the SCF. As guidance for a laptop:
on one core, water with cc-pVTZ takes under half a second, benzene with
cc-pVDZ about 6 s and benzene with cc-pVTZ about 90 s. With the fitted
integrals most of that time is the Hartree-Fock step, not MP2. Without
fitting the exact transformed integrals must fit in memory, and the program
refuses a run that needs more than 12 GB.

Limits: no gradient (so no optimisation, frequencies, scans or
transition-state searches), no solvent, no D3(BJ), no improved virtual
orbitals, no excited states, no polarizability or Raman. A deck that asks for
one of these stops before the SCF.

## Exchange and correlation apart

For a density functional the output also gives the functional's **exchange**
and **correlation** energies separately, and for every method the **exact
exchange** of the final orbitals. Comparing them shows where a functional's
error comes from, and whether the errors in exchange and in correlation cancel.

| Line (property) | Meaning |
|---|---|
| `energy_x_dft` (DFT Exchange Energy) | the exchange part of the functional, at the weight the functional gives it: all of PBE exchange for PBE, 75 % of it for PBE0, 90 % of TPSS exchange for TPSSh, 8 % Slater plus 72 % Becke 88 for B3LYP. For CAM-B3LYP and LC-wPBE it includes the attenuated (short-range) DFT exchange; their long-range exact exchange is in `energy_exchange_hf` |
| `energy_c_dft` (DFT Correlation Energy) | the correlation part of the functional |
| `energy_exchange_exact` (Exact Exchange Energy) | the Hartree-Fock exchange energy of the occupied orbitals at full weight and over the whole Coulomb operator, for Hartree-Fock (where it equals `energy_exchange_hf`) and for every functional, including those that contain no exact exchange |

`energy_x_dft` and `energy_c_dft` add up to `energy_xc`. wB97X has no such
split: Libxc evaluates it only as a whole, so these two lines are missing for
it. With density fitting the exact exchange is the fitted one.

**Example: the hydrogen atom.** With one electron there is no electron to
exchange with or to correlate with, so the exact exchange energy is minus the
Coulomb energy (the electron's repulsion with its own charge cloud is cancelled
completely) and the correlation energy is zero. Hartree-Fock satisfies both:
with aug-cc-pV5Z, `energy_exchange_hf` = −`energy_coulomb` = −0.31249 hartree and
the energy is −0.49999 hartree, against the exact −0.5. With the same basis set:

| | E | `energy_coulomb` | `energy_x_dft` | `energy_c_dft` |
|---|---|---|---|---|
| SVWN | −0.47867 | 0.29838 | −0.25641 | −0.02166 |
| PBE | −0.49998 | 0.30683 | −0.30176 | −0.00571 |
| PBE0 | −0.50132 | 0.30865 | −0.22730 (+ 0.25 × −0.30865 exact) | −0.00580 |

PBE exchange is 0.0051 hartree too weak (−0.30176 against −0.30683): part of
the electron's repulsion with itself is left over, the **self-interaction
error**. PBE correlation, which should vanish, is −0.0057 hartree. The two
errors nearly cancel, so the PBE energy of the H atom is close to −0.5. In
PBE0 a quarter of the exchange is exact, and the exchange error falls to
0.0042 hartree. The local density approximation (SVWN) misses 0.042 hartree of
exchange and has 0.022 hartree of spurious correlation.

Over a reaction, take the difference of each line between products and
reactants (or between a transition state and the reactant) and compare the
exchange difference of the functional with that of the exact exchange: where
the exchange error is large and the correlation difference has the opposite
sign, the functional is right for the wrong reasons.

The parts cost one more pass over the integration grid at the end of the run,
and, for a functional without exact exchange, one more exchange build.

## Excited states

Tick **Calculate excited states** under **Excited States** in **Theory
Details** to get the lowest excited states of the final geometry. Choose the
**Number of states** and the **Spin**: singlets, triplets, or both. With both,
the number applies to each spin.

The result is under **Properties > Electronic spectra > UV/Vis Spectrum** in
the Viewer: the absorption spectrum and a table with the energy, wavelength and
oscillator strength of each state. Select a state to see which orbitals the
electron leaves and enters.

The method follows from the theory you chose, with **Method** at Tamm-Dancoff:

- **Hartree-Fock gives CIS** (configuration interaction with single
  excitations). It is good for learning which excitations a molecule has, and
  for states where an electron moves far; its energies are often about 1 eV too
  high.
- **DFT gives TDA** (the Tamm-Dancoff approximation of time-dependent DFT). It is
  the better choice for comparing with a measured UV/Vis spectrum, best with
  B3LYP or PBE0. States where an electron moves far come out too low with these;
  use CAM-B3LYP or another range-separated functional for them.

A meta-GGA (r²SCAN, TPSS, TPSSh) has no excited states in ECCE-QM: the box is
greyed out for them, because the response of the kinetic-energy density is not
implemented.

**Method: Full (TD-DFT, TD-HF)** solves the complete equations. It takes
longer. Excitation energies are a little lower, and the oscillator
strengths of strong bands are better, so choose it to compare the height of the
bands with an experiment. It can fail where a bond is stretched or for a
diradical; the output then says so, and Tamm-Dancoff still works.

For an open shell (a radical or a triplet), choose **Unrestricted** under **Open
shells**; the setting is grey until you do. You get one list of states and no
choice of spin, and so does an unrestricted singlet. With Tamm-Dancoff the **Label** column of the table shows <S²> of
each state: about 0.75 is a doublet, about 2 a triplet, and a value well above
that of the ground state is a mixture that you should not trust. A
broken-symmetry singlet also gives one list.

From a closed shell, only singlets absorb light: the oscillator strength of a triplet is 0, so
triplets are in the table and give no peak. The energies are vertical, which means
that the atoms do not move. A state with an oscillator strength near 0, such as
n->pi\* in formaldehyde, is forbidden by symmetry and is seen only weakly in an
experiment.

The setting is grey for a restricted open shell, with a
solvent, and with improved (IVO) virtual orbitals, because ECCE-QM cannot
calculate excited states for them. It is not shown for a reaction path (IRC).

## The SCF step by step

For teaching. Tick **Keep every SCF step (teaching)** in **Theory Details** and
run the calculation. The results do not change. Then open **Properties**,
**Orbitals**, **SCF Process** in the Builder.

* The slider and the play buttons go through the steps. A click on a point of a
  plot goes to its step.
* The text says what the shown step does, with its energy, its change from the
  step before, the largest orbital gradient and the HOMO-LUMO gap. Below it the
  energy terms are added up to the total.
* The upper plot shows each energy term, measured from its last value, so all
  lines end at zero. The terms move far more than their sum.
* The lower plot shows up to five occupied and four empty orbitals next to the
  gap. Deep core levels are left out.
* **Equations** opens a text with the equations the run solved and what each
  letter in them stands for. For a density functional it lists the parts and
  their share: B3LYP, for example, is 20 % exact exchange and 80 % exchange from
  two density functionals, plus two correlation functionals. A calculation run
  with an older version of ECCE does not have this text.

A geometry optimisation or scan keeps the steps of its last geometry. These start
from the orbitals of the geometry before, so there are few of them: a single-point
energy shows more. If the program started the SCF a second time (see above), you
see the start that was kept.

## Density fitting

**Theory Details** has a **Density fitting** tick box under **Speed**, off by
default. It replaces the two-electron integrals of the Coulomb and the exact
exchange energy by an expansion in an auxiliary basis (also called RI-JK). It
works for every method, open shells included, and for energies, forces,
geometry optimisations, scans, frequencies, transition states and reaction
paths. Forces and optimisations, frequencies and transition-state steps gain
most, and larger molecules need much less memory; a single energy of a small
molecule gains little.

**Never mix total energies with and without density fitting** in one reaction
energy, barrier, scan or counterpoise correction. The fitted total energy is a
different number: for molecules of H to Cl the difference was up to 0.1
millihartree per atom, 0.17 with 3-21G and 0.36 with STO-3G; for Br with STO-3G
it is 1.8. When every energy of a comparison is fitted, these differences
cancel: the reaction and barrier energies tried change by at most 0.3 kJ/mol,
also with Sc, Zn, Ge, Se and Br. Compare Energies, the Reaction panel and the key data of a
workflow treat "density fitting" as part of the method, so they warn or show no
number when the two are mixed. Numbers you copy out yourself are not checked.
A calculation without this setting, such as an older one, used the exact
integrals.

The auxiliary basis follows from the basis set:

| Basis set | Auxiliary set | Made for it? |
|---|---|---|
| def2-SVP, def2-TZVP | def2-universal-JKFIT | yes |
| cc-pVTZ | cc-pVTZ-JKFIT (H, B-F, Al-Cl, Ga-Br) | yes |
| STO-3G, 3-21G, 6-31G, 6-31G\*, 6-31+G\*, 6-311G\*, cc-pVDZ, aug-cc-pVDZ | def2-universal-JKFIT | no, tried with ECCE-QM |

For the last row no set made for the basis is in ECCE. The set was accepted
because of these errors (fitted minus exact; four reactions of small molecules
of C, N, O, F and H with Hartree-Fock and B3LYP, and the barrier and reaction
energy of butadiene + ethene, also with PBE0; total energies of eight small
molecules of H to Cl). For comparison, def2-SVP with the set made for it: 0.21 and 0.10.

Where the SCF has [two solutions](#when-the-scf-has-two-solutions) close
together, a fitted run can end in another one than an exact run. The second
start described above settles most such cases (ethene twisted by 90 degrees,
square cyclobutadiene, H2 at 2.5 angstrom, ZnO). Of about 350 difficult cases
three were left, N2 and water with all bonds stretched to 2.2 angstrom
(closed-shell Hartree-Fock), where the two runs differ by 0.4 to 19 kJ/mol. **Prefer the exact
integrals for stretched bonds**, and if fitted and exact energies differ by much
more than the errors in the table below, take the solution with the lower
energy. When the gap between occupied and empty orbitals is small, the output
says that another solution is possible (`density_fitting_note`).

| Basis set | Largest error of a reaction or barrier, kJ/mol | Largest error of a total energy, millihartree per atom |
|---|---|---|
| STO-3G | 0.18 | 0.36 |
| 3-21G | 0.19 | 0.17 |
| 6-31G | 0.17 | 0.04 |
| 6-31G\* | 0.20 | 0.08 |
| 6-31+G\* | 0.21 | 0.07 |
| 6-311G\* | 0.16 | 0.05 |
| cc-pVDZ | 0.19 | 0.07 |
| aug-cc-pVDZ | 0.14 | 0.06 |

Any other basis set, and an element the auxiliary set does not have, stops the
calculation with a message that names it; tick the box off or choose another
basis set. The output names the auxiliary set (`density_fitting`).

The auxiliary sets come from the Basis Set Exchange, which gives Turbomole 7.3
as their origin. Cite F. Weigend, J. Comput. Chem. 2008, 29, 167
(def2-universal-JKFIT) or F. Weigend, Phys. Chem. Chem. Phys. 2002, 4, 4285
(cc-pVTZ-JKFIT).

## What you get

- the total energy, and its parts (nuclear repulsion, one-electron, Coulomb,
  exchange, exchange-correlation), with the functional's exchange and
  correlation apart and the exact exchange (see *Exchange and correlation apart*);
- orbital energies and occupations, the HOMO and LUMO, and the orbital
  coefficients, so the molecular orbitals can be drawn and the orbital
  diagram shown (the orbital diagram is shown by default; untick **Show the MO
  diagram for ECCE-QM calculations** in the **Molecular orbitals** box of
  **Edit > Preferences...** to hide it);
- atomic charges: Mulliken always, and on request Löwdin, CHELPG and
  Merz-Kollman charges, which are ticked under **Theory Details** and listed
  under Charges in the Viewer as methods beside Mulliken. CHELPG and
  Merz-Kollman charges are fitted to the electrostatic potential and are
  less dependent on the basis set than Mulliken charges; the electrostatic
  potential surface uses the CHELPG charges when they were requested;
- the density and its electrostatic potential, which the Viewer computes from
  the orbitals on a grid (**ESP on Density** under **Properties > Orbitals > Surfaces**). Within about 0.5 Å of a
  carbon or oxygen nucleus the grid does not resolve the 1s core density
  exactly; the surfaces drawn (isovalue 0.002) lie far outside that region,
  so the colours on them are not affected;
- the dipole moment and, for open shells, the expectation value of S^2;
- for Vibration and GeoVib, the frequencies, IR spectrum, normal modes,
  zero-point energy, thermal energy, enthalpy,
  entropy and Gibbs energy, and with **Raman activities** ticked, the Raman
  spectrum and the polarizability;
- with **Calculate excited states** ticked, the UV/Vis spectrum and the excited
  states.

## Practical limits

ECCE-QM keeps all two-electron integrals in memory. This makes each SCF cycle
fast, and it sets the size limit: the memory needed grows as the fourth power
of the number of basis functions, about 170 MB for 114 functions and about 4 GB
for 250. The program refuses a calculation whose integrals would need more
than 12 GB (about 330 functions), and ECCE warns before launching one with more
than 25 atoms or 150 basis functions. With density fitting the memory grows as
the third power only: about 0.3 GB for 250 functions. ECCE then warns from about
300 basis functions, where the fitted integrals need more than 0.5 GB. The
warning does not prevent the launch.
The larger basis sets matter here: water has 13 basis functions in 6-31G but
41 in aug-cc-pVDZ and 58 in cc-pVTZ, so a molecule that is quick with 6-31G*
can need much more memory and time with aug-cc-pVDZ or cc-pVTZ.

A frequency calculation needs six energy and force calculations per atom, so
its time grows roughly as the square of the number of atoms times the number
of basis functions. As a guide, measured on one computer (an Intel Core
i7-7700, four cores with two threads each, that was also busy with other work)
with B3LYP and 6-31G*: ethanol takes about two minutes for its frequencies,
and about ten minutes when Raman activities are included, a little over five
times as long. Benzene takes 10 minutes with Hartree-Fock and 23 minutes with
B3LYP on an 8-core desktop computer; a laptop with four cores takes about
twice as long. (These times are for the displaced-geometry method, still used
with Raman and for restricted open shells. Closed shells and unrestricted
calculations compute the second derivatives directly and are much faster:
benzene with B3LYP and 6-31G* takes under a minute on four recent cores, and a
16-atom transition state about a minute.) ECCE shows an estimate and asks before launching a frequency
run that is expected to take long, Raman activities included.

The displaced geometries of a frequency calculation are independent, so
ECCE-QM runs several of them at the same time, as many as the cores and the
free memory allow (each one holds its own integrals). On the computer above
this shortened ethanol from 134 to 111 seconds, and ethanol with Raman from 13
to 10 minutes; the gain is modest because the integrals and the integration
grid already use every core. `parallel_points false` in the input, or the
environment variable `ECCE_QM_SERIAL`, runs the points one after another.

The integrals and the integration grid run on as many processors as you ask for
in the Launcher (on this computer the default is all its cores), on Linux,
macOS and Windows. The output says how many threads were used (`threads`).

## How it was checked

The results were compared with ORCA 6.1.1 (and, for a subset, NWChem 7.2.3)
on small molecules: water, ammonia, methane, carbon monoxide,
nitrogen, hydrogen fluoride, benzene and open-shell oxygen, with the STO-3G,
6-31G*, def2-SVP, 3-21G and cc-pVDZ basis sets; water and hydrogen chloride
were also checked with 6-31G, 6-31+G*, 6-311G*, aug-cc-pVDZ and cc-pVTZ.

- Energies: Hartree-Fock agrees to about 1e-8 hartree. B3LYP, PBE and PBE0
  agree to about 1e-5 hartree; the remaining difference is the integration
  grid, which differs between programs.
- Orbital energies agree to about 1e-5 hartree for occupied orbitals.
- Forces agree with finite differences of the energy to 1e-8 hartree/bohr
  (Hartree-Fock) and 1e-6 (density functionals).
- Optimised geometries agree with ORCA's to 1.4e-4 Å in bond lengths
  and 0.007 degrees in angles.
- Frequencies agree with ORCA's analytic frequencies to 0.8 cm⁻¹, IR
  intensities to 0.07 km/mol, and the zero-point energy and Gibbs energy to a
  few microhartree. ORCA cannot compute restricted open shell frequencies, so
  those were checked against the curvature of ECCE-QM's own energies.
- The static polarizability agrees with ORCA's analytic (coupled-perturbed)
  value to 1e-3 bohr^3 in every tensor component at Hartree-Fock and B3LYP,
  and with NWChem's to 1e-4 bohr^3, for water, ammonia, carbon monoxide and
  hydrogen fluoride. Raman activities agree with ORCA's to 0.1 % and
  depolarization ratios to 3e-4 for water, ammonia and methane; the
  frequencies of those calculations agree to 1.5 cm⁻¹.
- The D3(BJ) dispersion energy agrees with ORCA's to 2e-9 hartree and its
  gradient to 3e-9 hartree/bohr, for the water dimer, benzene, the argon dimer
  and a sodium chloride ion pair with HF, PBE, B3LYP and PBE0.
- Löwdin charges agree with ORCA's to 1e-5 e. CHELPG charges agree with
  ORCA's within 0.005 e; the small differences come from the points where the
  potential is sampled, which each program chooses in its own way.
- The orbitals were checked in the Molden format against the program Multiwfn.

## Reporting a problem, and citing

Report a problem with ECCE-QM, with the input file (`ecceqm.qmin`) and the
output file (`ecceqm.qmout`) if you can, on the ECCE issue tracker on GitHub.
A calculation that gives a different energy from another program is worth
reporting too, with the version of that program and its settings.

When you publish results from ECCE-QM, cite ECCE as described in [How to cite
ECCE](citing-ecce.md), and name the functional and basis set you used, as for
any calculation. The functionals are evaluated with Libxc and the integrals
with Libcint; their authors ask to be cited as well (S. Lehtola et al.,
SoftwareX 7, 1 (2018); Q. Sun, J. Comput. Chem. 36, 1664 (2015)).
A calculation with D3(BJ) should cite the method: S. Grimme, J. Antony,
S. Ehrlich and H. Krieg, J. Chem. Phys. 132, 154104 (2010), and S. Grimme,
S. Ehrlich and L. Goerigk, J. Comput. Chem. 32, 1456 (2011).
