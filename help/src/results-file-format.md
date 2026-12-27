# The results file format (results.h5)

`results.h5` is ECCE's own file for what a calculation produced. It has two
purposes.

1. **Start the next calculation from the last one.** A later calculation in
   any code can take the geometry from an earlier one, and the Hessian and
   the orbitals as a starting guess where the basis sets allow it.
2. **Take less space.** One small file replaces bulky ones such as a
   Gaussian checkpoint file or an ORCA `.gbw` file. A `results.h5` is never
   larger than the smallest file it replaces (for the smallest molecules
   a few kilobytes of fixed file overhead are the only exception).

The file is in HDF5 format, so any HDF5 tool reads it. All values are in
atomic units: lengths in bohr, energies in hartree, charges in electrons.
Frequencies are in cm⁻¹. The attribute `format_version` at the top of the
file is 1.

## What the file holds

| Group | Contents |
|---|---|
| `provenance` | code, code version, method, basis set name, name and sha256 of the source file, converter version |
| `nucleus` | `atomic_number`, `label`, `charge` when the code treats only the valence electrons, and `mass` (amu) when the code gives the masses it used |
| `geometry` | `coord` (frames x atoms x 3, bohr), `energy` (one per frame, hartree). Scans and paths are further frames |
| `cell` | `lattice` (3 x 3, bohr), `pbc` flags, for periodic calculations |
| `basis` | shells: atom, angular momentum, Cartesian or spherical, exponents, coefficients. The attribute `type` is `GTO` (Gaussian functions) or `STO` (Slater functions, with the principal quantum number in `shell_n`); `orthonormal` is 1 for the semiempirical methods of MOPAC |
| `ecp` | core potentials: the atoms, their names and the number of core electrons each one replaces |
| `mo/<n>` | `coefficient` (MOs x AOs), `energy`, `occupation`, `symmetry` labels when the code gave them; attributes `spin` and `geometry` |
| `hessian/<n>` | Cartesian Hessian, upper triangle row by row, hartree/bohr2; attributes `geometry`, `method` |
| `gradient/<n>`, `charges/<scheme>`, `multipoles/<n>` | gradient, atomic charges (Mulliken, ESP, ...), dipole and quadrupole |
| `vib/<n>` | `frequency`, `ir_intensity`, `reduced_mass`, `mode` (modes x 3N) |
| `tensors/<name>` | polarizability, Raman and other tensors; `stress` of a crystal (hartree/bohr³, sign as the program prints it); excited states of ECCE-QM (`excitation_energy`, `excited_multiplicity`, `oscillator_strength`, `transition_dipole`, `excitation_amplitude`) |
| `bands` | plane-wave codes, along the band path: k-points (in reciprocal lattice vectors), distance (1/bohr), names of the corners, energies [spin, k-point, band] (hartree); attributes: Fermi level, gap, number of filled bands |
| `bands_scf` | the same at the k-points of the SCF, with their weights |
| `dos` | density of states per cell: energy (hartree), density (states per hartree) and number of states below; with spin polarisation the total, spin up and spin down |
| `trajectory/<n>`, `series/<n>` | molecular dynamics: a reference to the trajectory file (name, checksum, frames, time step; the coordinates are not copied) and time series such as energy and temperature |

Density and overlap matrices are not stored. They are computed from the
basis when needed.

Everything that belongs to one geometry carries the attribute `geometry`,
the index of the frame in `geometry/coord`. Empty groups are left out.

## Orbitals: the AO order

The columns of `mo/<n>/coefficient` follow one fixed order for every code.

- Atoms in the order of `nucleus`, shells in the order of `basis`.
- Spherical shells: m = 0, +1, -1, +2, -2, and so on. p shells are x, y, z.
- Cartesian shells: xx, xy, xz, yy, yz, zz (and the same pattern for f).
- Every atomic orbital is normalised to 1. The shell coefficients are for
  unnormalised primitives, so only their ratios matter.

The converters take care of the differences between programs. The
attribute `ao_convention` in `provenance` says which convention the source
file turned out to use.

## When ECCE writes it

Every finished calculation whose orbitals ECCE has parsed gets a
`results.h5`, stored with the calculation beside its other outputs (for
example `Outputs/results.h5` in a local calculation). It is written at the end
of the job store, the step that parses the output and stores the properties
after a run, and again after **Re-Parse Outputs**. The original files of the
code stay where they are.

The file is made from what ECCE has parsed, not from a second reading of the
output: the geometry of the last step, the orbitals (alpha and beta, with
their energies and occupations) in the basis set stored with the calculation,
and, where the code gave them, the total energy, atomic charges per scheme,
the dipole moment, the final gradient and the vibrational frequencies and
IR intensities. This works for every code whose orbitals ECCE reads and whose
basis is Gaussian: ECCE-QM, ORCA, Gaussian 16, NWChem and xtb. A calculation
without orbitals gets a file when it has vibrations, a path or band energies.
MOPAC is described below. Calculations stored before this was added have none until you make one
(see `ecce-results write` below); nothing else changes for them.

### MOPAC

Only calculations made with ECCE 9.8 or later, with **Results file for ECCE
(orbitals, vibrations)** ticked in the Theory Details (the default), contain
the keyword `AUX(PRECISION=9,MOS=99999,XP,XS)`. MOPAC then writes `mopac.aux`, which ECCE
stores with the output and reads when it makes `results.h5`. The file
supplies the Slater basis, the orbitals, the force constants and the atomic
masses. Without **Print molecular orbitals**, or above 2000 basis functions, the keyword is
`MOS=0` and `mopac.aux` contains no orbitals.

- The energy is the heat of formation, not a total energy. The attribute
  `energy` in `provenance` states this.
- The orbitals of these methods refer to orthonormal functions: the overlap
  matrix is the unit matrix, and the attribute `orthonormal` is 1. The overlap
  of the Slater functions must not be used with these coefficients.
- Force constants and vibrations are stored in the orientation of the
  geometry. MOPAC calculates them in another orientation.
- For a state from configuration interaction (C.I.) the orbitals are left
  out, because several configurations describe the state.

`mopac.aux` is used only if it is complete and has the atoms, the structure
and the heat of formation of the calculation, and if its orbitals pass the
checks below. Otherwise `results.h5` is made from the parsed output alone,
and the run log gives the reason. The state of the calculation does not
change. A calculation made with an earlier version of ECCE keeps its input
and has no `mopac.aux`. To obtain one, tick **Results file for ECCE** in the
Theory Details of a copy of the calculation and run it.

### CP2K

A CP2K calculation started from ECCE does not write its orbitals to a Molden
file, because ECCE does not request the section `&MO_MOLDEN`. Its
`results.h5` therefore has no orbitals. For a file with orbitals, add
`&MO_MOLDEN` to the section `&DFT` / `&PRINT` of the input, run the
calculation, and convert the Molden file and then the output with
`ecce-results convert` (see below).

## What is checked

Each time the file is written ECCE computes the overlap matrix of the basis
and tests two things:

- tr(PS) equals the number of electrons of each spin, to 1e-4 relative;
- C'SC = 1 over the occupied orbitals, to 1e-5.

For MOPAC S is the unit matrix. The orbitals and occupations must also give
the population that MOPAC prints for every function, to 0.001.

The result is one line in the calculation's run log, with the numbers. A
failed check never fails the job. The file is still written, with the
attribute `checks` at the top set to `failed: ...` (it reads `ok: ...`
otherwise), and the views ignore a file marked failed.

## Which views read it

The Density Map, the Density Profile, the density-field command
(`ecce-density-field`) and the composition shown in the MOs panel take their
orbitals and basis from `results.h5` when the calculation has an unmarked
one, and from the stored properties and basis set otherwise. Both routes give
the same numbers. For MOPAC these views and the MOs panel always use the
stored properties. Setting the environment variable `ECCE_RESULTS_H5=0`
switches the file off for writing and reading.

## Looking at a file

```
h5dump -n results.h5
python3 -c "import h5py; f = h5py.File('results.h5'); print(f['mo/0/coefficient'].shape, f['geometry/coord'][0])"
```

## The ecce-results command

```
ecce-results convert calc.molden results.h5
ecce-results convert calc.fchk results.h5
ecce-results convert calc.hess results.h5
ecce-results convert mopac.aux results.h5
ecce-results convert cp2k-MOS-1_0.molden results.h5
ecce-results convert cp2k.out results.h5
ecce-results export molden results.h5 out.molden
ecce-results show results.h5
ecce-results check results.h5
ecce-results write <calculation folder or URL>
ecce-results write <calculation folder or URL> out.h5
```

`convert` chooses the reader from the file name: `.molden` (also
`.molden.input`), `.fchk`, `.hess`, `.aux` (MOPAC) or a CP2K output (`.out`, `.cp2kout`). A
`.hess` file or a CP2K output is added to an existing `results.h5`, so convert
the orbitals first. CP2K's Molden file (`&MO_MOLDEN`) holds the basis and
orbitals; the output adds the energy, forces, Mulliken charges and the GTH
pseudopotentials. The orbitals hold valence electrons only, so the file records
the effective nuclear charge and, per atom, the pseudopotential and how many
core electrons it replaces. `export molden`
writes the geometry, basis and orbitals as a Molden file that ECCE-QM,
xtb, ORCA tools and most viewers read. `show` prints what the file holds.

`write` makes the file for a calculation that has none, from its stored
properties, in the same way as the job store does, and prints the check line.
Without `out.h5` the file is stored with the calculation; with it, the file is
written there and the calculation is not changed.

`check` tests that the conversion kept the physics and exits with 1 when it
did not:

- the number of electrons from the density matrix equals the occupations,
  tr(P S) = N;
- the orbitals are orthonormal, C-transpose S C = 1, to 1e-6;
- frequencies computed from the stored Hessian (mass weighted, rotations and
  translations projected out) agree with the frequencies the code printed to
  within 0.5 cm⁻¹.

## What is covered

| Code | Stored | From | Status |
|---|---|---|---|
| xtb | geometry, orbitals | Molden file | done |
| ORCA | geometry, orbitals, Hessian, frequencies, modes | Molden file, `.hess` | done |
| Gaussian 16 | geometry, basis, orbitals, Hessian, gradient, charges, dipole, frequencies | formatted checkpoint (`.fchk`) | done |
| ECCE-QM | geometry, orbitals, charges, dipole, energy | stored properties, see above | done |
| MOPAC | geometry, orbitals in an orthonormal Slater basis, charges | output file | planned |
| NWChem | geometry, orbitals, Hessian | Molden output, `.hess` | planned |
| CP2K | geometry, basis, orbitals, energy, forces, Mulliken charges, pseudopotential names and core charges | Molden file (`&MO_MOLDEN`) and output file, converted by hand | done; not yet automatic after a job |
| Quantum ESPRESSO, ECCE-PW | cell, structure, energy, forces, stress, levels at the k-points, band path, density of states; no wavefunctions | written after the run | done |
| GROMACS | cell, energies, temperature, pressure series; a reference to the trajectory | `.edr`, `.xtc` | planned |

The same rule holds for every code: the file is smaller than the smallest
format it replaces.
