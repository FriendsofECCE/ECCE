# ECCE-PW: where the time goes, single precision, and an NVIDIA card (#1544)

Status: the processor's matrix products and Fourier transforms use AVX2 where the processor has it, and early iterations can run in single precision (`ECCE_PW_SINGLE=1`, off by default because of the open fault below). With `ECCE_PW_CARD=1` the early iterations (bands and density) run on an NVIDIA card in single precision (`gpu_scf.cpp`, `gpu_bands.cpp`, kernels in `gpu_kernels.c`); the last ones, the energy, forces and stress are calculated in double precision on the processor. It is off by default. Without a card, with too little memory, after a failure or for a very small calculation one sentence on stderr says so and the processor does the work. `ECCE_PW_CARD=host` runs the card's kernels on the processor, for tests.

Whole runs with forces and stress, wall time in s, RTX 3050 against 4 threads of an i7-7700, one run each on a desktop in use:

| System | Processor, double | With the card | Difference of energy (Ry), forces (Ry/bohr) |
|---|---|---|---|
| Si2 | 0.47 | processor (too small; the card took 0.95) | - |
| Si8, 36 Ry | 2.8 | 1.8 | 0, 6e-8 |
| MgO, 8 atoms, 80 Ry | 3.2 | 1.4 | 0, 4e-7 |
| Al slab, 8 atoms | 6.4 | 3.9 | 2e-10, 2e-7 |
| water, 8 Angstrom box, 80 Ry | 6.1 | 5.2 | 0, 1e-7 |
| Si64, 24 Ry | more than 59 (stopped) | 69 (other runs beside it) | 0, 5e-8 against another computer |

Si64: an iteration takes 0.4 to 1.3 s with the card and 7 to 16 s on the processor, but the last one, in double precision, 14 s; forces and stress took 32 s. For water the potential (2.5 s) dominates, which is not on the card.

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

Open fault: with single precision `pw_relax_unit` failed in 2 of 8 counted runs ("the cell relaxes", "its energy is that of a run from scratch"). In double it failed in none of 28 runs with the new code and none of 12 with the old. The cause is not known. The runs differ from each other although the input is the same; find out first why.

## Next
0. The open fault of single precision above; whether relaxations with the card show it is not known.
1. The last iteration, forces and stress in double precision on the processor are now most of the time of Si64.
2. The potential of water on the processor (two FFTs run on one thread, and the local part is transformed again each time).
3. The projectors of all k-points are held twice, with and without D; D could act on the small matrix instead.
