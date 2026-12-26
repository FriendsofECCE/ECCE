# ECCE-PW: where the time goes, single precision, and an NVIDIA card (#1544)

Status: the processor's matrix products and Fourier transforms use AVX2 where the processor has it, and early iterations run in single precision (`ECCE_PW_SINGLE=0` switches that off). For the card there is one kernel, `pw_fft` (`src/pw/gpu_kernels.c`). It compiles to PTX, but has never been run, on a card or on the processor, and nothing calls it.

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

## Estimate for the card (not measured)
Assumed for an RTX 3050 in single precision: matrix products 1 to 2 TFlop/s (measured for real numbers in `docs/ml/gpu.md`; the processor reaches 45 to 55 GFlop/s in double and 90 to 115 in single for complex ones), and FFTs limited by memory, about 0.1 ms for 45^3 there and back. The single-precision iterations would then be some 6 times faster than in double on the processor. With a fifth of the band work left in double on the processor, 8 atoms gain about 2.7 times over AVX2 in double, hence about 1.8 times over the processor as it is now. For 64 atoms perhaps 3 times, a guess without a profile. Double precision on this card (about 0.1 TFlop/s) gains nothing for matrix products. A card with full double precision could do the last iterations too.

## Next
1. Run `pw_fft` in host mode against `Fft::toReal`, then on the card against the processor's single-precision FFT (0.11, 0.49 and 2.1 ms for 36^3, 60^3 and 90^3). Stop if it is not at least 5 times faster.
2. Before the card, on the processor: the potential of water (half the time; two FFTs run on one thread, and the local part is transformed again each time).
3. `solve<float>` in `davidson.cpp` is the part to move to the card as a whole.
