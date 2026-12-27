# ecce-pw: the built-in plane-wave code

A small plane-wave DFT code for teaching (#1032). So far it reads
norm-conserving pseudopotentials (#1184) and finds the self-consistent density,
the total energy and the bands of insulators (#1185) and metals (#1187). As the code
ECCE-PW it is set up, run and read in ECCE (#1189); `-DECCE_OFFER_PW=OFF` leaves
the code, the program and its pseudopotentials out of a build. Research stays
with Quantum ESPRESSO and CP2K.

Source `src/pw/` (library `eccepw`, no wx; command line `ecce-pw`), tests
`tests/pw/`, pseudopotential files `third_party/pseudodojo/`.

## Build

    cmake -S src/pw -B build-pw -G Ninja
    cmake --build build-pw -j2
    ctest --test-dir build-pw

or inside the ECCE build, where `ECCE_BUILD_PW` builds and tests it without
installing it (ON; OFF by default in a build without ecce-qm). C++17. It uses
Eigen and libxc, from the system or downloaded at configure time as for ecce-qm
(`src/qm/deps.cmake`), PocketFFT (`third_party/pocketfft`), and OpenMP when the
compiler has it.

## Use

    ecce-pw [-o OUT] [--threads N] INPUT    a calculation; without -o the output goes to the screen
    ecce-pw check FILE.upf ...         what the file holds; exit status 1 if one cannot be used
    ecce-pw form FILE.upf Q [Q ...]    its form factors at |G| = Q (1/bohr)

A calculation ends with status 0, with 241 when the SCF did not converge (the
output says so) and with 1 after an error, whose reason is the last line of the
output and on stderr.

## Input

Silicon, 2 atoms:

    title Silicon
    functional pbe
    pseudo_dir third_party/pseudodojo/pbe
    cutoff 36 ry
    kpoints 4 4 4 shift 0.5 0.5 0.5
    lattice angstrom
      0.000 2.733 2.733
      2.733 0.000 2.733
      2.733 2.733 0.000
    end
    atoms fractional
      Si 0.00 0.00 0.00
      Si 0.25 0.25 0.25
    end

One keyword per line; `#` starts a comment. Keywords and units may be written in
small or capital letters, atom names and files as they are. Every energy has
its unit: `ry`, `hartree` or `ev`. An unknown word is an error.

| keyword | meaning | default |
|---|---|---|
| `title TEXT` | copied to the output | none |
| `functional pbe` or `lda` | must agree with the pseudopotential files | required |
| `dispersion d3bj` | D3(BJ) dispersion correction, with `functional pbe` only | `none` |
| `pseudo_dir FOLDER` | where the files are; a relative path starts at the input file | folder of the input |
| `pseudo NAME FILE` | the file of the atoms called NAME | `NAME.upf` |
| `cutoff E UNIT` | kinetic energy of the plane waves of the bands | required |
| `density_cutoff E UNIT` | the same for the density | 4 times `cutoff` |
| `fft_grid N1 N2 N3` | FFT grid | smallest that holds the density, as Quantum ESPRESSO chooses it |
| `kpoints N1 N2 N3 [shift S1 S2 S3]` | Monkhorst-Pack grid, each shift 0 or 0.5 of a step | this or `kpoint_list` required |
| `symmetry yes\|no` | calculate only the k-points that the crystal's symmetry leaves different, and take the mean of density, forces and stress over the operations; those that do not fit the FFT grid or the k-points are left out. A relaxation keeps the symmetry of its start: displace an atom or say `no` to let it break | yes |
| `kpoint_list` ... `end` | lines `k1 k2 k3 weight`, in reciprocal lattice vectors; weights are scaled to the sum 1 | |
| `kpath` ... `end` | band structure, see below | none |
| `path_bands N` | bands along the path, at least one empty | half the electrons + 4, or `bands` if larger |
| `dos yes\|no` | density of states, see below | no |
| `dos_grid N1 N2 N3` | its k-points, from Gamma without a shift | twice the grid of `kpoints`; required with a list |
| `dos_range LOWEST HIGHEST ev` | energies from the Fermi level, or from the highest filled level | from 1 eV below the lowest level up to where bands are missing |
| `dos_step E UNIT` | distance of the energies | 0.05 eV |
| `dos_width E UNIT` | a Gaussian of this width at each level, as in `smearing gaussian` | linear tetrahedra |
| `dos_projected yes` | divides it by the orbitals of the atoms (Löwdin): a table with a column per site and shell, and `none` for what they do not hold | no |
| `dos_sites NAME...` | a name for each atom, in their order; atoms of one name share a column; several lines add up | the name of the species |
| `dos_bands N` | bands per k-point, at least one empty | as `path_bands` |
| `bands N` | bands per k-point, at least half the electrons | filled bands + 1; with smearing 1.2 times half the electrons, at least 4 more than half |
| `smearing KIND` | partial occupations, for metals: `cold` (or `marzari-vanderbilt`), `gaussian`, `methfessel-paxton` (first order), `none` | `none` |
| `smearing_width E UNIT` | width of the smearing, `degauss` of Quantum ESPRESSO | 0.02 ry |
| `spin yes` | two densities, spin up and down (collinear); without a smearing `total_moment` is needed | no |
| `start_moment NAME M` | Bohr magnetons per atom of that name to start from, one line per name; atoms called `Fe1` and `Fe2` (with `pseudo`) can start opposite | 1 for every atom; 0 for names left out |
| `total_moment M` | the moment of the cell held at M; without it the smearing has one Fermi level for both spins and the moment is a result | free |
| `convergence E UNIT` | largest estimated error of the total energy | 1e-10 hartree |
| `max_iterations N` | of the SCF | 60 |
| `compute_on automatic`, `processor` or `card` | where the early iterations run; `automatic`: on an NVIDIA graphics card when the calculation is large enough to gain ([gpu.md](gpu.md)) | `processor` |
| `mixing X` | part of the new density taken in, 0 to 1 | 0.7 |
| `kerker Q` | damps changes of long wavelength; Q in 1/bohr, 0 = off | 0; with smearing 0.8 |
| `forces yes` or `no` | forces on the atoms, see below | `no` |
| `stress yes` or `no` | stress tensor and pressure of the cell, see below | `no` |
| `relax atoms`, `cell` or `no` | moves the atoms, or cell and atoms together, to the nearest minimum of the energy, see below | `no` |
| `relax_force F UNIT` | largest force allowed at the end; `ry/bohr`, `hartree/bohr` or `ev/angstrom` | 2e-4 hartree/bohr |
| `relax_energy E UNIT` | largest change of the energy in the last step | 1e-5 hartree |
| `relax_pressure P UNIT` | with `relax cell`: largest component of stress minus target; `kbar` or `gpa` | 0.5 kbar |
| `pressure P UNIT` | target pressure of `relax cell` | 0 |
| `relax_steps N` | most geometries calculated | 100 |
| `lattice bohr` or `angstrom` ... `end` | three lattice vectors, one per line | required |
| `atoms fractional`, `bohr` or `angstrom` ... `end` | lines `NAME x y z`, and `fixed` after them for an atom that `relax` may not move | required |
| `charge Q` | charge of the cell, with a uniform background; no stress, no `relax cell` | 0 |
| `vibrations yes` | Gamma-point frequencies from finite differences of the forces, after `relax` if that is given; translations, and the rotations of a single molecule in vacuum, are given as 0 | no |
| `vibration_step X bohr` | displacement of the atoms, at most 0.2 bohr | 0.02 bohr |

### Metals

    smearing cold
    smearing_width 0.02 ry
    kpoints 12 12 12 shift 0.5 0.5 0.5

In a metal a band is filled in one part of the zone and empty in another. With a
sharp step at the Fermi level the energy jumps as k-points cross it; a smearing
spreads each level over the width. The output then has the Fermi level, the
smearing term, the total energy with it (the quantity that is minimal, and the
one forces and stress belong to), and `without smearing`, the total extrapolated to zero
width. Cold smearing is a good choice: its total energy hardly depends on the
width. Use more k-points for a smaller width, and check both.

Without `smearing` a cell with an odd number of electrons is refused, and a
warning appears when an empty band lies below a filled one at the k-points used.

### Dispersion

`dispersion d3bj` adds the DFT-D3 correction with Becke-Johnson damping (S. Grimme
et al., J. Chem. Phys. 2010, 132, 154104 and J. Comput. Chem. 2011, 32, 1456) with
the parameters for PBE; `functional lda` with it is refused. It depends on the
atoms alone, so it is calculated once per geometry, and it is included in the total
energy, the forces, the stress and the relaxation. The energy has a line of its
own, `dispersion D3(BJ)`. The two-body term is summed over the images of the atoms
up to 94.87 bohr and the coordination numbers up to 40 bohr, the distances of
Quantum ESPRESSO; both are in the output. The three-body term is left out: pw.x
leaves it out with `dftd3_threebody = .false.` and includes it by default. The code
is `src/qm/d3`, shared with ECCE-QM. All images are summed for all atoms: that
takes some milliseconds for a small cell, so symmetry is not used for it.

### Band structure

    kpath
      0.5 0.5 0.5  L      20
      0.0 0.0 0.0  Gamma  20
      0.5 0.0 0.5  X
    end

Each line is a point in reciprocal lattice vectors, its label (one word) and the
number of steps to the next point; the last line has none. 0 steps jumps to the
next point (for paths such as `X U|K Gamma`). After the SCF has converged the
bands are calculated at these points in its fixed potential.

The output lists, between the lines `Band structure:` and `End of band
structure`, for every point a line `path NUMBER DISTANCE K1 K2 K3 LABEL` (`-`
between corners, distance in 1/bohr) and then the energies in eV, eight to a
line. Below follow the highest filled and the lowest empty level with their
places, the smallest direct gap, and the band gap, called direct or indirect.
These are the extremes on the path, not of the whole zone. With smearing the
heading has the Fermi level, and the summary names the bands that cross it; the
gap follows only when none does. ECCE reads the
path with its labels and the energies (`BANDPATH`, `BANDS`) but has no view for
band structures yet; the `bands` group of `results.h5` has room for the k-points
and energies, not for labels.

### Density of states

With `dos yes` the bands are calculated on a denser grid of k-points in the fixed
potential of the converged SCF. Between the lines `Density of states:` and `End of
density of states` stands one line per energy: the energy (eV, the same zero as the
bands), the states per eV and cell (both spins), and the states below the energy.
The second number is the mean over one step, so that no narrow band falls between
two energies. After the block follows one line for an insulator, `highest filled
level on this grid`, `lowest empty level` and `gap` (eV, over the k-points of the
density of states) with the number of states below the gap, or for a metal the Fermi level on this grid and the density of states
there. A warning names the energy above which bands were not calculated.
Only points that symmetry leaves different are calculated: 47 of 1000 for silicon on 10 x 10 x 10. The points of a band path are all calculated.

### Forces

`forces yes` adds after the energies, in Hartree/bohr and cartesian axes, one line
per atom in the order of the input:

    Forces (Hartree/bohr)
          1 Si     -0.0061959731    0.0192568600    0.0077964023
          2 Si      0.0061959731   -0.0192568600   -0.0077964023
    End of forces

They are minus the derivative of `TOTAL ENERGY`; for a metal that is the total
with the smearing term, not `without smearing`. The parts are those of the local
and the nonlocal potential, the core correction and the Ewald sum. A fifth
corrects for the density of the last iteration not being fully self-consistent:
the potential still changes by dV, and the density missing is taken to move with
the atoms as the free atoms' densities do. It vanishes with convergence. In a
silicon and an aluminium cell it took away between 40 and 95 % of the error of
runs stopped after 3 or 4 iterations, but not every time: forces need a converged
SCF all the same.

The forces do not quite add up to zero, because the exchange-correlation energy
changes slightly when all atoms move against the FFT grid (3.5e-6 Ry/bohr in NaCl
at 88 Ry). The same share of this net force is taken off every atom, as Quantum
ESPRESSO does, and `Net force removed` states it. In a relaxation with some atoms
held fixed it is not taken off (`Net force kept`): the free atoms then move against
the grid, and only the full force is the slope of the energy that is being minimised.
Forces add 2 to 5 % to the time.

### Stress

`stress yes` adds after the energies the stress tensor in Hartree/bohr^3 and, in
the last three columns, in kbar (10 kbar = 1 GPa), in cartesian axes:

    Stress (Hartree/bohr^3, then kbar; positive where the cell pushes outwards)
      x   0.000019120093  -0.000246912663  -0.000302280683        5.625     -72.644     -88.934
      y  -0.000246912663   0.000006923161  -0.000180904558      -72.644       2.037     -53.224
      z  -0.000302280683  -0.000180904558   0.000016849126      -88.934     -53.224       4.957
    End of stress
    Pressure             4.206 kbar = 0.4206 GPa

It is minus the derivative of `TOTAL ENERGY` with respect to a strain of the cell
and all atoms, divided by the volume: Quantum ESPRESSO's sign, so that a cell that
wants to expand has a positive pressure, a third of the trace. The parts are the
kinetic energy, the Hartree, exchange-correlation, local and nonlocal terms, the
core correction, the Ewald sum, and a correction for an unconverged density as for
the forces.

The derivative is taken at a constant set of plane waves. Energies of cells of
different size at one cutoff have different sets, so the pressure from an
energy-volume curve differs until the cutoff is high enough (Pulay stress). Stress
needs a higher cutoff than energy differences do. It adds 5 to 11 % to the time.

### Relaxation

`relax atoms` moves the atoms in the given cell until the largest force and the
change of the energy in the last step are both below their limits. The output has
one block per geometry, always of this form:

    Relaxation step     2  accepted
      energy                  -8.3721129644 Hartree
      enthalpy                -8.3721129644 Hartree
      change                  -0.0017695161 Hartree
      largest force            0.0049490602 Hartree/bohr
      pressure                    17.684741 kbar
      largest stress              17.719219 kbar from the target
      volume                   292.07153494 bohr^3
      lattice (bohr)
           -0.0189650326     5.2713949285     5.2727709841
            5.2479716821     0.0056808528     5.2481250988
            5.2659590074     5.2647363686    -0.0123064726
      atoms (fractional; force, Hartree/bohr)
        Si     0.0100000000   0.0000000000  -0.0000000000    -0.00155481    0.00469520   -0.00017554  fixed
        Si     0.2644931816   0.2452746237   0.2524256158     0.00155481   -0.00469520    0.00017554
    End of step

`enthalpy`, `pressure`, `largest stress` and `volume` are there with `relax cell`
only. `change` is that from the best geometry before, of the enthalpy if there is one.
The largest force is that of the atoms that may move. `rejected` is a step that
raised the energy; the next one starts again from the best geometry. After `Relaxed
in N steps` the bands, energies and forces of the last geometry follow, and the
stress and band structure if asked for. A run that does not get there writes `NOT
RELAXED` with the reason, the results of the best geometry, and ends with status 241.
A `WARNING` follows either line when the end looks like a collapse rather than a
minimum: the cell volume below half or above twice that of the start, or two atoms
closer than 0.5 Å or than 60 % of the shortest distance at the start (periodic
images included). The run goes on; check the structure before using the result.

Steps come from a BFGS model of the second derivatives, limited to a length (at
first 0.3 bohr over all atoms) that grows or shrinks with how well the model
foretold the energy. Each SCF starts from the bands of the best geometry and its
density, of which the free atoms' part is moved with the atoms.

`relax cell` changes the lattice vectors too, without turning the crystal, until
every component of the stress is within `relax_pressure` of the target. With
`pressure P UNIT` the enthalpy, energy plus pressure times volume, is minimised. A
`fixed` atom keeps its fractional coordinates.

All steps use the plane waves chosen in the starting cell: with a new choice in
each cell the energy would jump as waves come and go. The effective cutoff thus
changes with the volume. At the end the relaxed cell is calculated once more with
the waves that the cutoff gives in it, and the output states the difference:

    Relaxed in 5 steps with the plane waves of the starting cell; what follows is the relaxed cell with its own
    Fresh plane waves: 4693 for the density instead of 4477; energy -0.00002791 Hartree (-0.00001395 per atom), pressure -0.114 kbar

Everything after it is of this last calculation. If the pressure there is not small
enough, relax again from the relaxed cell or, better, raise the cutoff. Relaxed
lattice constants against the minimum of an energy-volume curve (bohr, PBE):

| | cutoff | k-points | relaxed | curve | difference |
|---|---|---|---|---|---|
| Si, from 10.30 | 24 Ry | 4 x 4 x 4 | 10.3546 | 10.3574 | -0.026 % |
| | 36 Ry | | 10.3559 | 10.3568 | -0.009 % |
| | 48 Ry | | 10.3566 | 10.3567 | 0.000 % |
| Al, from 7.80 | 20 Ry | 8 x 8 x 8 | 7.6173 | 7.6576 | -0.526 % |
| | 30 Ry | | 7.6254 | 7.6326 | -0.095 % |
| | 45 Ry | | 7.6325 | 7.6328 | -0.003 % |
| | 60 Ry | | 7.6325 | 7.6326 | -0.001 % |

A relaxation finds the nearest minimum, and an atom without a force by symmetry is
not moved, even from a saddle point. Check the k-points before trusting small
displacements: aluminium with 4 atoms and 2 x 2 x 2 k-points leaves the fcc
places. A shifted grid may also lack the symmetry of the crystal (a shifted grid
in the primitive fcc cell does) and gives small forces where there should be none.

### What ECCE reads

`scripts/parsers/eccepw.desc` names the lines and `eccepw.parse` reads them:
energy and error of each iteration, k-points with their energies, Fermi level or
gap, total energy, forces (kept as the gradient), stress, pressure, the accepted
steps of a relaxation with cell and places, the band path, the wall time. The
tables under `NOT CONVERGED` are not read. A change of these lines needs a change
there; `tests/pw/ecce_results_test.py` checks it (`--program` with a new run). `SCF limit`
in the heading is the limit for the error, shown in ECCE's Progress box.

## What is calculated

The Kohn-Sham equations in plane waves with separable norm-conserving
pseudopotentials, for spin-paired electrons in filled bands or, with smearing,
partly filled ones. The bands
come from a block Davidson method, the density is mixed by Pulay's method, the
functional is evaluated by libxc with the core correction of the file, and the
ions' energy is an Ewald sum. Of k and -k one is calculated; other symmetry is
not used.

With smearing of width w a level e holds 2 f(x) electrons, x = (mu - e)/w, and mu
is found by bisection so that the bands hold all electrons. The smearing term
s = w dF/dw is minus temperature times entropy for a thermal distribution. The
total F depends on the width as E(0) + c w^n with n = 2 (Gaussian), 3 (cold) or 4
(Methfessel-Paxton, first order), hence `without smearing` = F - s/n. Cold and
Methfessel-Paxton occupations may exceed 1, and the latter may be negative; the
Fermi level taken is the solution next to the Gaussian one.

The output holds the crystal, the settings, one line per SCF iteration, the bands
(eV) at each k-point, the highest filled and lowest empty band at these
k-points, the energy terms in Hartree and Rydberg, the total energy, and the
time. Total energies are those of the pseudo-atoms: only differences between
calculations with the same files, functional and cutoffs mean anything. Band
energies have no absolute zero either (the average potential is a convention).

### Precision

The early iterations of an SCF run in single precision, which saves about a fourth of
the time. The last ones, and every density, energy, force and stress, are in double
precision; the results are those of a run in double throughout, within the limits of
the SCF. `ECCE_PW_SINGLE=0` in the environment keeps everything in double precision
and `ECCE_PW_BASELINE=1` keeps the AVX2 instructions of the processor unused; both
are for tests. Measurements: `gpu.md`.

## Limits

- Without `smearing`, the test for a metal sees only the k-points used.
- A smearing wider than about a tenth of the gap changes the energy of an
  insulator or semiconductor; leave it out there.
- Spin is collinear: no spin-orbit coupling. With `spin yes` bands along a path come as
  two blocks, spin up and spin down, and a density of states as the total and both spins.
- The moment found can depend on the start: compare the energies of several.
- No Hubbard U, no hybrid functional. The dispersion correction is D3(BJ) for PBE,
  without its three-body term.
- No restart file: each run starts from the atomic densities.

## Comparison with Quantum ESPRESSO

Twelve common crystals, with pressures, times and relaxed lattice constants, are in
[validation.md](validation.md).

Against pw.x 6.7 with the same files, cutoffs, FFT grids and k-points, without
symmetry in either program (`tests/pw/scf_reference.json`, inputs included):

| crystal | functional | cutoff, Ry | k-points | total energy, difference per atom, Ry |
|---|---|---|---|---|
| Si, 2 atoms | PBE | 36 | 4x4x4 shifted | +1.2e-6 |
| Si, 2 atoms | LDA | 32 | 4x4x4 shifted | +1.5e-7 |
| Si, 8 atoms | PBE | 24 | 2x2x2 | +1.2e-6 |
| Si, triclinic cell, no symmetry | PBE | 24 | 2x2x2, shifted along b | +1.1e-6 |
| diamond | PBE | 82 | 4x4x4 | +1.3e-6 |
| NaCl | PBE | 88 | 2x2x2 | +3.8e-6 |
| MgO | PBE | 84 | 2x2x2 shifted | +5.4e-6 |

Band energies differ by at most 0.054 meV, empty bands included. The separate
terms (one-electron, Hartree, exchange-correlation, Ewald) agree to 1e-5 Ry per
atom; the largest differences are in NaCl, -8.6e-6 (Hartree) and +7.3e-6
(one-electron). They depend on the density to first order, the total only to
second.

Metals (`tests/pw/metals_reference.json`), PBE, width 0.02 Ry unless noted:

| crystal | cutoff, Ry | k-points, shifted | smearing | total, Ry per atom | Fermi level, meV | smearing term, Ry |
|---|---|---|---|---|---|---|
| Al, fcc | 30 | 6x6x6 | Gaussian | -1.0e-6 | -0.008 | +2e-9 |
| Al, fcc | 30 | 6x6x6 | cold | -1.0e-6 | -0.001 | +3e-9 |
| Al, fcc | 30 | 6x6x6 | Methfessel-Paxton | -1.0e-6 | -0.001 | +3e-9 |
| Al, fcc | 30 | 6x6x6 | cold, 0.08 Ry | -1.1e-6 | -0.002 | +2e-9 |
| Na, bcc, 9 electrons | 60 | 4x4x4, not shifted | cold | +4.8e-6 | +0.003 | +1e-10 |
| Cu, fcc, 19 electrons | 90 | 4x4x4 | cold | **+1.9e-5** | +0.020 | -2e-8 |

Band energies differ by at most 0.07 meV.

Most of the PBE differences come from one constant. pw.x 6.7 behaves as if it
used the rounded 0.031091 of the original Perdew-Wang correlation inside PBE;
libxc uses 0.0310907, as PBE defines it. With the rounded constant put into ecce-pw for a
trial, the differences became Si +1.4e-7, NaCl +2.8e-7, MgO +1.8e-6, Na +7e-7 and
Cu +6.4e-6 Ry per atom (Al -1.8e-6). ecce-pw keeps libxc's value.

### Energy against width

Al, 20 Ry, 16x16x16 shifted k-points; total energy, and extrapolated to zero
width, in mRy per atom from -4.631440 Ry:

| width, Ry | Gaussian | extrapolated | cold | extrapolated | Methfessel-Paxton | extrapolated |
|---|---|---|---|---|---|---|
| 0.01 | -0.140 | +0.002 | +0.007 | 0.000 | +0.002 | +0.001 |
| 0.02 | -0.566 | -0.003 | +0.008 | +0.024 | -0.002 | +0.006 |
| 0.04 | -2.219 | -0.035 | -0.072 | -0.020 | -0.034 | -0.025 |
| 0.06 | -4.943 | -0.044 | -0.157 | -0.049 | -0.043 | -0.041 |
| 0.10 | -13.644 | -0.059 | -0.515 | -0.114 | -0.049 | -0.050 |

### Mixing of long cells

Al, 8 layers along 001 with one displaced: 9 iterations with the default
`kerker 0.8`, 19 with `kerker 0`. 6 layers with a vacuum of two: 13 and 18. The
energies are the same.

## Which files it reads

UPF version 2, norm-conserving and separable (`pseudo_type="NC"`), scalar or
non-relativistic, projectors up to f. Refused with the reason: ultrasoft, PAW,
semilocal, bare Coulomb, fully relativistic (spin-orbit), UPF version 1, and
damaged files (cut off, wrong number of values, a D matrix that is not
symmetric or couples different l, a local potential that does not go as -Z/r).
`PP_INFO` is skipped unread, since generators put free text there.

UPF is in Rydberg; everything in the library is in Hartree and bohr.

## What the SCF gets (`src/pw/formfactor.hpp`)

Functions of q = |G| or |k+G|, without the cell volume:

| function | definition |
|---|---|
| `localShort(q)` | 4 pi int r^2 [V(r) + Z erf(r)/r] j0(qr) dr |
| `localLong(q)` | -4 pi Z exp(-q^2/4)/q^2 |
| `localZero()` | limit of V(q) + 4 pi Z/q^2 for q to 0: the G = 0 term of a neutral cell |
| `projector(i, q)` | 4 pi int r^2 beta_i(r) j_l(qr) dr |
| `rhoAtom(q)`, `rhoCore(q)` | atomic valence density and core density; q = 0 gives the number of electrons |
| `orbital(i, q)` | atomic orbitals, for the first wavefunctions |

Each call integrates over the whole mesh: call once per shell of equal |G|, and
tabulate the projectors if many k-points make that slow.

**The local integral stops at 10 bohr**, as in Quantum ESPRESSO. The PseudoDojo
files for Cu, and less so Ni, Fe and Zn, leave -Z/r beyond about 9.5 bohr
by up to 0.004 Hartree bohr, an error of the generator. Integrated to the end of
the mesh it changes the G = 0 term of Cu by 1.0 Hartree bohr^3, which is
0.24 Hartree per atom in fcc Cu, and depends on the volume.

## Which pseudopotentials

Licences read at the source on 2026-12-22. All sets are optimised
norm-conserving Vanderbilt potentials, scalar relativistic.

| set | licence | in ECCE's packages? | functionals | size per element |
|---|---|---|---|---|
| **PseudoDojo 0.4** (chosen) | [CC BY 4.0](https://github.com/abinit/pseudo_dojo#license) | yes, with credit, the licence and a note of changes | PBE, PBEsol, LDA | 110 to 420 kB |
| SG15 1.2 (second choice) | [CC BY-SA 4.0](http://www.quantum-simulation.org/potentials/sg15_oncv/) | yes, as separate unchanged files; a changed file must keep the same licence | PBE only | 65 to 115 kB |
| SPMS | [GPL 3](https://github.com/SPARC-X/SPMS-psps) | not taken: GPL terms would apply to those files | PBE | not looked at |

PseudoDojo is chosen because its licence is the simplest, it has LDA as well as
PBE, a tested cutoff for every element, a core correction and atomic orbitals
for the first wavefunctions. SG15 has no LDA and no atomic orbitals; its site
gives no cutoff per element (its paper tests at 60 Ry). Its meshes end at 6
bohr, so the atomic density of the Si file holds 3.954 of 4 electrons; the
reader accepts that with a warning, and a starting density has to be rescaled. The licence covers the
files; ECCE's own BSD-type licence is unchanged by shipping them beside it.

Included are the files (PBE, and LDA for Si) that the solids in the teaching examples and the
usual first examples need; cutoffs are the table's own hints in Hartree for the
wavefunctions (low / normal / high). The density needs four times as much.

| element | cutoff PBE | kB | valence | | element | cutoff PBE | kB | valence |
|---|---|---|---|---|---|---|---|---|
| H | 32 / 36 / 42 | 108 | 1 | | Al | 16 / 20 / 26 | 273 | 3 |
| C | 37 / 41 / 45 | 171 | 4 | | Si | 14 / 18 / 24 | 225 | 4 |
| O | 36 / 42 / 48 | 138 | 6 | | Cl | 25 / 29 / 33 | 159 | 7 |
| Na | 38 / 44 / 48 | 269 | 9 | | K | 33 / 37 / 43 | 361 | 9 |
| Mg | 38 / 42 / 48 | 207 | 10 | | Cu | 42 / 46 / 52 | 279 | 19 |

With these also Li, N, F, P, S, Ar, Ca, Ti, Fe, Ni, Zn, Ga, Ge, As, Ag, Cs, Au
and Po (PBE; normal cutoffs N 42, Cs 25, Po 32), and Si for LDA (12 / 16 / 22):
28 elements, 6.8 MB (1.9 MB compressed). They cover the teaching examples and
common materials.

## Tests

- `pw_unit`: a Gaussian pseudopotential with known transforms, written as UPF
  and read back, on an even and a logarithmic mesh; the bundled files against
  six-point interpolation with Gauss-Legendre quadrature; the G = 0 limits; the
  electrons of the atomic density; the files that must be refused.
- `pw_files`: every bundled file is accepted without a warning.
- `pw_reference`: the bare local potential of Si (PBE, LDA) and fcc Cu crystals
  on the FFT grid of Quantum ESPRESSO 6.7 (agreement 2e-9 Ry), stored in `tests/pw/qe_reference.json`
  (made by `make_qe_reference.py`), against a Fourier sum of these form factors.

- `pw_scf_unit`: Ewald sums against Madelung constants, FFT, spherical
  harmonics, k-point grids, the exchange-correlation potential as the derivative
  of its energy, and Davidson against a full diagonalisation.
- `pw_dispersion`: D3(BJ) of graphite, silicon and a cell without symmetry against
  Quantum ESPRESSO 6.7 (`tests/pw/d3bj_qe.txt`), forces and stress against
  differences of the energy, molecules in a wide box against ECCE-QM and ORCA, and
  its part in the energy, forces and stress of a whole calculation.
- `pw_scf_reference`: the comparison above. Limits: 1e-5 Ry per atom for the
  total and each term, 1 meV for every band. It covers the projectors too.
- `pw_metals_reference`: metals against pw.x 6.7 (`make_metals_reference.py`, which
  made `metals_reference.json`): as above, with the smearing term, and the Fermi
  level within 1 meV; for Cu 2.5e-5 Ry, see the comparison.
- `pw_metals`: Al with 1 and 4 threads, energy against width for the three
  smearings, a path through the Fermi level, Si with a narrow smearing.
- `pw_forces`: forces on a moved atom in Si, NaCl and Al (4 atoms, cold smearing)
  against central differences of the total energy, step 1e-4 bohr, limit 1e-5
  Ry/bohr (found: 9e-7 at most). `pw_scf_unit` has the correction for a run stopped
  early, which must halve the error at least.
- `pw_relax_unit`: the minimiser on functions with a known minimum; the relaxed cell
  of Si at 20 kbar against strained cells with the same plane waves
- `pw_relax`: a moved atom in Si2 and Al4 returns to its place, symmetric and fixed
  atoms stay
- `pw_relax_cell`: Si and Al against energy-volume curves within 0.5 %, Si at 50 kbar,
  a sheared cell of Si becomes cubic
- `pw_relax_reference`: relaxed atoms and cells against pw.x, within 3e-3 bohr and
  1e-5 Hartree; skipped until `make_relax_reference.py` has made `relax_reference.json`
- `pw_relax_unit`, `pw_relax_unit_double`: cells of Si that end at the same place, and
  water with the oxygen held to 1e-6 Hartree/bohr, with single precision and without
- `pw_kernels_run`, `pw_single_run`: energy, forces and stress of Si with AVX2, and with
  early iterations in single precision, against plain double precision
- `pw_vibration_unit`: the orbitals carried from the k-points of a crystal with symmetry to
  those of a displaced one solve its Hamiltonian (diamond, wurtzite, iron with spin)
- `pw_vibrations`: frequencies with symmetry and without within 0.2 cm-1, the highest mode
  against the curvature of the energy within 1.5 cm-1: Si, a layer of SiC, iron with spin (with symmetry only);
  NaCl on two grids within 2 cm-1 (11 without the sum rule for each atom); the rotations of H2 and H3+ in a box
- `pw_forces_reference`: the same crystals against pw.x, within 2e-5 Ry/bohr; skipped
  until `make_forces_reference.py` has made `forces_reference.json`.
- `pw_stress`: strained Si (all six components), NaCl (xx, yz) and Al (4 atoms, cold
  smearing, all six) against central differences of the total energy of cells
  strained by 1e-3 with the plane waves of the unstrained one, limit 0.1 kbar (found:
  0.0035 at most). Each term alone, with the bands held fixed, agrees within 0.0005 kbar.
- `pw_stress_reference`: against pw.x's stress from the same file, within 0.5 kbar;
  skipped until it has been made.
- `pw_scf_invariance`: the energy does not change with the number of threads, the
  mixing, a shift of all atoms, or the choice of the 8-atom cell for 2 atoms.
- `pw_scf_cutoff`: more plane waves lower the energy, in decreasing steps.
- `pw_scf_input`: wrong input is refused with its reason; a metal and a run that
  did not converge say so.

- `pw_bands`: a path in Si: the bands of the SCF at shared k-points, distances,
  labels, gap, wrong input.
- `pw_dos`: Si has no states between the band edges of the path and 8 below; Al
  against free electrons (Fermi level, density of states there, the square root).
- `pw_dos_reference`: Si and Al against dos.x (`make_dos_reference.py` makes
  `dos_reference.json`; skipped until it is there).
- `pw_bands_reference`: Si along L-Gamma-X against pw.x 6.7, every level within 1 meV
  (`make_bands_reference.py` made `bands_reference.json`).

The files with stored Quantum ESPRESSO numbers are made by
`make_qe_reference.py` and `make_scf_reference.py`, which need `pw.x`.
