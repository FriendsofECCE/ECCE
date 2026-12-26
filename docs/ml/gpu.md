# ECCE-ML on an NVIDIA graphics card

Status: the whole evaluator runs on a card (`ecce-ml --card`, `src/ml/gpu_evaluator.cpp`, `gpu_kernels.c`), with correct numbers but no useful gain yet on the small card it was measured on. `ecce-mlp-driver` does not use it: the setting, the log line and the panel do not exist.

## Rules
- Without a card everything runs as before. No CUDA toolkit to build or run, nothing of NVIDIA's in the package: `src/gpu/device.cpp` opens the library of the graphics driver (`libcuda.so.1`, `nvcuda.dll`) at run time.
- One source per set of kernels, plain C (`src/gpu/kernel.h`). clang makes PTX text from it (`src/gpu/make_ptx.sh`, the result is committed as `*_ptx.inc`); the ordinary compiler makes the same kernels for the processor, so the numbers are tested without a card. After a change of a kernel run `make_ptx.sh`; the test `gpu_ptx_current` fails otherwise.
- A kernel is a row of phases (`GPU_THREADS`) with a barrier behind each. What a thread keeps between phases is `GPU_PRIVATE`. A launch is cut into pieces of `maxBlocks` blocks: the desktop waits while a piece runs.

## Where the time goes
Magnesium oxide, model medium-mpa-0 (128 channels, l up to 3, 2 layers), single precision, one core; about 100 neighbours per atom.

| Atoms | Time of energy and forces | Memory |
|---|---|---|
| 64 | 0.055 s | 0.19 GB |
| 512 | 0.46 s | 0.20 GB |
| 2000 | 1.74 s (0.27 s with 8 threads, 0.21 s with 16) | 0.45 GB |

Shares at 2000 atoms: matrix products of the radial networks 59 % (hidden layers 15, weights forward 23, back 21), sum over neighbours 25 % (forward 8, back 17), linear layers 8 %, products of up to three components 3 %, geometry and neighbour list 3 %, rest 2 %.

## Data and kernels
Arrays as in `evaluator.cpp`: channels run fastest, then (l, m), then atoms. Edges are sorted by receiving atom, then by the sender's element. All arrays stay on the card between kernels; the exceptions are named here.
1. The processor makes, in double precision, neighbour list, harmonics, radial basis, density factor and pair repulsion, and sends them in single precision (about 0.15 kB per edge).
2. `gpu_gemm`: the hidden radial layers and all linear maps. `ml_activate`: activation with derivative.
3. First layer: `ml_sums` adds hidden functions x harmonics over the neighbours of one element, one matrix product applies the weights, `ml_spread` multiplies by the features of the element. Back in the same way, `ml_sums_back`. The processor's evaluator does the same (`gatherSums`).
4. Other layers: `ml_couple` makes the coupling numbers of each edge; `ml_gather` makes the radial weights of a path in registers and sums over neighbours at once. `ml_gather_back` makes the weights again, with their derivative along the distance, so that neither is written to memory. The sums into atoms and senders are atomic, so the last digits differ from run to run.
5. `ml_contract` (forward and back) and `ml_scale`.
6. The scalar features go to the processor, which computes readout and energy in double precision. At the end the card returns, per edge, dE/dr of the radial part and dE/dY; the processor makes forces and virial from them in double precision, so the forces sum to zero.

A model with more than 128 channels, a number of channels that is not a multiple of 8, more than 64 hidden functions or l above 3 is refused with a sentence.

## Memory
Per edge: 0.5 kB per layer for the hidden functions, 0.7 kB for the coupling numbers and their gradient, 0.3 kB for the rest. Per atom about 60 kB. There are no batches; the largest structure tried has 5000 atoms (485 000 edges).

## Speed of the matrix product
Measured with `gpu-selftest card` on a GeForce RTX 3050 (6 GB, 2304 cores; at the 1.5 to 1.7 GHz it runs at, the peak is 6.8 to 7.7 TFlop/s). Multiply-adds were fused from the start. What each change brought, for 1280 x 64 x 4096 and for 1280 x 1024 x 2048, where the result is small beside the work:

| Change | 1280 x 64 x 4096 | 1280 x 1024 x 2048 |
|---|---|---|
| 8 x 8 numbers per thread, blocks of 128 x 64, unrolled, 16-byte loads from shared memory | 995 GFlop/s | 2180 |
| the result written 16 bytes at a time | 1410 | 2150 |
| 8 loads from the card's memory on their way at once | 1780 | 2900 |
| 16 of the inner dimension at a time instead of 32 | 2020 | 2960 |

Added to Y instead of written, the first shape is about a quarter slower. What limits it: for the first shape the memory, as 5 kB of result per edge take 0.10 of the 0.33 ms at the full 168 GB/s; hence no such array is written in the evaluator. For the second one shared memory, which gives 128 bytes per clock and multiprocessor only to loads of 8 bytes or more (16 threads per clock): with 8 x 8 numbers per thread the loads need as many clocks as the multiply-adds, so both would have to be busy all the time. Tiles of 16 x 8 or 8 x 12 need fewer loads, but the registers then hold fewer threads and it is slower. PTX for newer cards only (sm_70) gives 8 % more; sm_50 is kept.

The self-test, which adds to Y and takes scattered columns, now gives 1350 GFlop/s for the first shape (1150 transposed). The version with 4 x 4 numbers per thread gave 970 (750 transposed) in that test, but timed on a card that had not yet reached its clock rate and not repeated since: the gain between the two is not a clean comparison.

## Speed of the evaluator
Magnesium oxide, medium-mpa-0, energy and forces, single precision. The two columns come from two computers: the card sits in one with a slower processor of 8 threads, which does the processor's part; the processor columns are from one with 20 threads that also did other work.

| Atoms | 8 threads before / after the change to the first layer | 16 threads before / after | Card |
|---|---|---|---|
| 64 | 0.013 / 0.011 s | 0.017 / 0.010 s | 0.013 s (4 threads), 0.044 s (8 threads) |
| 512 | 0.094 / 0.078 s | 0.101 / 0.081 s | 0.074 s (4 threads, earlier kernels), 0.093 s (8 threads) |
| 2000 | 0.37 / 0.29 s | 0.31 / 0.28 s | 0.24 to 0.27 s |
| 5000 | - / 0.72 s | - / 0.62 s | 0.56 s |

Steps of molecular dynamics were not measured; the inverse of these times is their upper limit (about 4 per second for 2000 atoms, on the card and on the processor alike).

Kernels at 2000 atoms, each timed alone (`ECCE_GPU_TIMES=1`), ms: ml_gather_back 67, gpu_gemm 29, ml_gather 27, ml_contract 16, ml_activate 9, ml_sums_back 3, ml_couple 2.5, others 3; together 157. The remaining 0.1 s are the processor's part and the copies, not yet divided further.

Next steps, in this order:
1. The 0.1 s outside the kernels: time it by parts. Suspects are the copies from ordinary memory, the harmonics made twice, the single-threaded sum of forces and lists, and vectors made anew at every call.
2. `ml_gather_back`: three times `ml_gather` for twice the products. Suspects are the atomic sums into the senders (2800 per edge) and too few threads in flight because of its shared memory and registers. Not measured yet.
3. `gpu_gemm`: products of 128 x 128 for many atoms, limited by reading and writing the features.

## Precision
Medium-mpa-0, card against the double-precision evaluator (disturbed structures):

| Structure | Energy per atom | Largest force error | Largest stress error |
|---|---|---|---|
| ethanol, 9 atoms | 1.5e-7 eV | 3.3e-6 eV/Angstrom | - |
| silicon, 64 | 9.7e-8 eV | 2.5e-6 | 6.5e-9 eV/Angstrom^3 |
| water, 192 | 9.7e-8 eV | 5.8e-6 | 1.7e-8 |
| MgO, 64 | 4.9e-8 eV | 1.9e-6 | 1.3e-8 |

The kernels run on the processor (`--card-on-processor`) give errors of the same size. Tests that remain to be written: these comparisons as ctests with the small models of `src/ml/tests/data`, and one per kernel.

Planned setting: Auto, CPU, Graphics card. Auto should take the card only where a measurement shows a gain.
