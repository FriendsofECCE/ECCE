# ecce-pw: the built-in plane-wave code (stage 1: pseudopotentials)

A small plane-wave DFT code for teaching (#1032). This stage (#1184) reads
pseudopotentials and gives the SCF (#1185) what it needs from them. ECCE does
not offer ecce-pw yet: it is not registered as a code and not installed.
Research stays with Quantum ESPRESSO and CP2K.

Source `src/pw/` (library `eccepw`, no wx; command line `ecce-pw`), tests
`tests/pw/`, pseudopotential files `third_party/pseudodojo/`.

## Build

    cmake -S src/pw -B build-pw -G Ninja
    cmake --build build-pw -j2
    ctest --test-dir build-pw

or inside the ECCE build, where `ECCE_BUILD_PW` (ON) builds and tests it
without installing it. C++17, no dependencies.

## Use

    ecce-pw check FILE.upf ...         what the file holds; exit status 1 if one cannot be used
    ecce-pw form FILE.upf Q [Q ...]    its form factors at |G| = Q (1/bohr)

## What it reads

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

With Si LDA (12 / 16 / 22) that is 2.4 MB. The teaching examples also use N
(36 / 42 / 48, urea), Cs (19 / 25 / 29, CsCl) and Po (28 / 32 / 38, simple
cubic), 0.8 MB together. A useful full set for one functional is those and Li,
F, P, S, Ar, Ca, Ti, Fe, Ni, Zn, Ga, Ge, As, Ag, Au: 28 elements, 6.6 MB (1.8 MB
compressed).

## Tests

- `pw_unit`: a Gaussian pseudopotential with known transforms, written as UPF
  and read back, on an even and a logarithmic mesh; the bundled files against
  six-point interpolation with Gauss-Legendre quadrature; the G = 0 limits; the
  electrons of the atomic density; the files that must be refused.
- `pw_files`: every bundled file is accepted without a warning.
- `pw_reference`: the bare local potential of Si (PBE, LDA) and fcc Cu crystals
  on the FFT grid of Quantum ESPRESSO 6.7 (agreement 2e-9 Ry), stored in `tests/pw/qe_reference.json`
  (made by `make_qe_reference.py`), against a Fourier sum of these form factors.

The projectors are not compared with Quantum ESPRESSO yet; the SCF energies do
that (#1185).
