# ECCE-PW: where the time goes, single precision, and an NVIDIA card (#1544)

Status: the processor's matrix products and Fourier transforms use AVX2 and all threads. With `compute_on automatic` (large calculations) or `compute_on card` the early iterations (bands and density) run on an NVIDIA card in single precision (`gpu_scf.cpp`, `gpu_bands.cpp`, kernels in `gpu_kernels.c`); the last ones, the energy, forces and stress are calculated in double precision on the processor. Without the keyword the processor does everything. Without a card, with too little memory or after a failure one sentence on stderr says so and the processor goes on.

For tests: `ECCE_PW_CARD` counts instead of the keyword (`0`, `1` = automatic, `always`, `host` = the card's kernels on the processor); `ECCE_PW_CARD_FAIL=<stage>:<n>` makes the n-th `prepare`, `solve`, `density`, `electrons` or `finish` fail; `ECCE_PW_CARD_MEMORY=<MB>` takes the card for a smaller one. `run_tests.py ... card host` or `card always` compares whole runs with the processor. Early iterations of the processor run in single precision too; `ECCE_PW_SINGLE=0` keeps them in double.

When the processor takes over: at an error below 10 times the tolerance or 1e-12 times the electrons, after three slow steps of the mixing at the finest accuracy, when a k-point does not converge, or after a failure. A failure in the density repeats the whole iteration, because the occupations came from the card's bands. A run counts as converged only after an iteration of the processor in which the solver converged at every k-point.

Whole runs with forces and stress, convergence 1e-11 Hartree, wall time in s of the whole program, RTX 3050 and 4 threads of an i7-7700, the better of two runs on a desktop in use:

| System | 9.8.0-beta.1, processor | Processor | With the card |
|---|---|---|---|
| Si2, 24 Ry, 4x4x4 | 0.65 | 0.30 | processor (too small) |
| Si8, 36 Ry, 2x2x2 | 4.9 | 1.5 | 1.1 |
| MgO, 8 atoms, 80 Ry, 2x2x2 | 4.0 | 1.7 | 1.1 |
| Al slab, 8 atoms, 24 Ry, 4x4x1 | 7.1 | 2.1 | 1.5 |
| water, 8 Angstrom box, 80 Ry | 9.2 | 4.8 | 3.9 |
| Si64, 24 Ry, one k-point | not run | more than 58 (stopped) | 25 |

The energies of all finished runs agree to 1e-10 Hartree. Early iterations of the processor run in single precision in the second and third column.

For water the potential takes 1.5 s, more than half of it libxc: not worth moving. Automatic uses the card from 40000 plane waves times bands: at 9500 (Al4) the card is slower.

H on a band (Si8, 45^3): the transforms there and back with V and the kinetic part take 0.018 ms on the card, 0.16 in single precision on the processor; the projectors 0.022 ms. A line of n = r1 r2 points (r up to 15) is two butterflies in registers with one pass through the shared memory between them; lengths without such a pair take the older kernels.

Single precision: |residual|^2 stalls at about 3e-13 Hartree^2, so the card stops at 1e-12. No sum has more than 2048 terms in single precision: longer ones left the bands orthonormal to 1e-6 only. The driver compiles the kernels at the first start (2 to 3 s) and keeps the result.

All times: 4 cores with 4 threads (i7-7700), a desktop with other programs running, one run each.

## Profile before the change (share of the time in percent)
| System | FFT | Projectors | Orthogonalisation | Subspace products and rotation | Diagonalisation | Density | Exchange-correlation and potential |
|---|---|---|---|---|---|---|---|
| Si2, 4x4x4 | 56 | 14 | 14 | 9 | 0.5 | 3 | 3 |
| Si8, 2x2x2 | 29 | 26 | 23 | 18 | 0.7 | 2 | 2 |
| MgO, 8 atoms, 80 Ry | 24 | 16 | 36 | 20 | 0.5 | 2 | 1 |
| Al slab, 8 atoms | 24 | 33 | 23 | 16 | 0.3 | 3 | 1 |
| water in an 8 Angstrom box | 21 | 6 | 10 | 5 | 0 | 7 | 51 |

Si64 did not finish within 58 s, so it has no profile.

## Processor: wall time in s
| System | Baseline, double | AVX2, double | AVX2, single then double |
|---|---|---|---|
| Si2 | 1.03 | 0.79 | 0.65 |
| Si8 | 5.82 | 3.61 | 2.46 |
| MgO | 8.40 | 4.66 | 3.31 |
| Al slab | 14.89 | 9.68 | 6.77 |
| water | 5.92 | 4.69 | 4.22 |

That table is from the first version, which compiled Eigen and pocketfft for AVX2. The kernels are now plain loops of our own, so that no AVX2 copy of a shared function reaches an older processor. Inputs of the same kind but not the same, the better of two runs, on a busy machine:

| System | Baseline, double | AVX2, double |
|---|---|---|
| Si2 | 1.19 | 0.57 |
| Si8 | 3.55 | 2.04 |
| MgO | 4.45 | 2.14 |
| Al slab | 4.22 | 2.39 |
| water | 5.88 | 4.46 |

Total energies agree to all printed digits (1e-10 Ry), the number of iterations is the same, and forces of the last two columns differ by at most 5e-8 Ry/bohr.

Rule: single precision only while the wanted |residual|^2 is 1e-10 or more, and never in an iteration that could be the last. Density, energies, forces and stress are always in double precision. `ECCE_PW_BASELINE=1` switches AVX2 off, for tests.

Single precision against double, at the same geometry (Si2, Si8, MgO, Mg, Al slab, water, Fe with spin; AVX2 and baseline): the same number of iterations, energies within 1e-11 Ry, forces within 2e-7 Ry/bohr, stress within 1e-3 kbar. Relaxations with 1 and with 4 threads: 61 cells of Si and 24 starts of MgO, Mg, Al, a triclinic cell, water, two slabs and Fe all converge, in single and in double, to the same lattice within 1e-6 bohr.

Wall time of the SCF in s, 4 threads on a desktop processor shared with other programs, the best of three runs:

| System | Baseline, double | Baseline, single first | AVX2, double | AVX2, single first |
|---|---|---|---|---|
| Si2 | 0.29 | 0.23 | 0.20 | 0.16 |
| Si8 | 2.01 | 1.36 | 1.43 | 1.13 |
| MgO, 8 atoms | 2.11 | 1.56 | 1.49 | 1.14 |
| Al slab, 8 atoms | 3.56 | 2.65 | 2.49 | 1.78 |
| water | 3.18 | 2.37 | 2.59 | 2.01 |

The threads add their parts of the density in a fixed order, so that a run repeats to the last digit. That costs no time that can be measured (Si8 1.51 s before and 1.43 after, slab 2.44 and 2.49; with 8 threads 1.41 and 1.43, slab 2.34 and 2.35).

## Next
1. Si64: the last two iterations in double precision take about half of the time. At the Gamma point real wavefunctions would halve them.
2. The projectors of all k-points are held twice on the card, with and without D; D could act on the small matrix instead.
