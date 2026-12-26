# ECCE-ML on an NVIDIA graphics card

Status: the evaluator runs on a card (`ecce-ml --card`, `src/ml/gpu_evaluator.cpp`, `gpu_kernels.c`) and is several times faster than the processor of an ordinary computer. `ecce-mlp-driver` uses it (`device=auto|cpu|card` in the deck, "Compute on" in Theory Details). Tests: `ml_neighbours`, `ml_kept_*`, `ml_card_host_*` (the kernels on the processor), `ml_card_*` (skipped without a card), `ml_driver`. Not compiled or tried: Windows.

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
Magnesium oxide, medium-mpa-0, seconds for energy and forces. Card and processor are in the same computer: GeForce RTX 3050 (6 GB), 4 cores with 8 threads.

| Atoms | Card | Processor, single precision, 8 threads | Processor, double, 8 threads |
|---|---|---|---|
| 64 | 0.0095 | 0.025 (0.096 on a busier machine) | 0.123 |
| 512 | 0.051 | 0.313 | 0.545 |
| 1728 | 0.166 | 0.837 | 1.538 |

The processor columns were measured on another occasion, before the neighbour list was kept between steps; the card's are medians of 20 calls with moving atoms while three other programs computed. A processor with 20 cores is about as fast as this card.

What the last changes brought at equal conditions (4 threads, both programs run one after the other): 0.0109 to 0.0095, 0.056 to 0.051 and 0.186 to 0.164 s. The rest of the difference to the earlier 0.025, 0.107 and 0.224 s comes from using one thread per core: with 8 threads on 4 cores the parts of the processor wait for each other, and beside other programs the new version is then slower than the old one (0.14 s for 512 atoms). `OMP_NUM_THREADS`, when set, is obeyed.

Parts of a call at 1728 atoms (`ECCE_GPU_PARTS=1`), ms: waiting for the card 54 forward and 76 back; on the processor harmonics and radial basis 25, forces 6, neighbour list 3, readout 3, download 1.6, other 2. The card stands still during the processor's part.

Molecular dynamics, 64 atoms: 100 steps per second (2000 steps, 0.0099 s per step). 8 atoms: 0.0046 s per step.

Next steps for speed:
1. `ml_gather_back` (67 ms of 157 in the kernels at 2000 atoms), untouched. By counting, not by measurement: an edge reads 11 kB of senders' features and adds 11 kB to them atomically, and two products of 1280 x 64 are made per edge. To try first: the kernel without the atomic sums, and without the second product, to see the share of each.
2. Harmonics and radial basis: sines and cosines of the radial functions one by one; a loop the compiler can vectorise.

## Precision
Medium-mpa-0, card against the double-precision evaluator (disturbed structures):

| Structure | Energy per atom | Largest force error | Largest stress error |
|---|---|---|---|
| ethanol, 9 atoms | 1.5e-7 eV | 3.3e-6 eV/Angstrom | - |
| silicon, 64 | 9.7e-8 eV | 2.5e-6 | 6.5e-9 eV/Angstrom^3 |
| water, 192 | 9.7e-8 eV | 5.8e-6 | 1.7e-8 |
| MgO, 64 | 4.9e-8 eV | 1.9e-6 | 1.3e-8 |

The kernels run on the processor (`--card-on-processor`) give errors of the same size.

Dynamics at constant energy, 8 atoms of MgO, 600 K at the start, 20 ps with steps of 2 fs; drift of the total energy in eV per atom and ps: card 3.6e-8, processor single 4.4e-8, processor double 5.3e-8. Single precision adds no visible drift. Not measured for a larger or a molecular system.

Vibrations by finite differences (0.01 Angstrom), 64 atoms of MgO, 192 frequencies, card against the processor in double precision: largest difference 0.011 cm-1, mean 0.002. Water: 0.01 cm-1. Ethanol: 0.02 cm-1, the lowest at 60.89 and 60.91. The output has two decimals. So `auto` may use the card for vibrations.

Optimisation in single precision (processor, BFGS, MgO 64): converges to thresholds of 1e-4, 1e-5 and 3e-6 eV/Angstrom, not to 1e-6 within 60 steps.

## The setting of ecce-mlp-driver
- `device=cpu`: never the card. `device=card`: the card, whatever its speed. `device=auto` (also without the keyword): for dynamics, optimisation and vibrations the driver times the card and the processor on the structure and takes the faster one; a single energy and `dtype=float64` stay on the processor.
- An optimisation on the card with a threshold below 2e-4 eV/Angstrom runs to 2e-4 there and is finished on the processor in double precision. 2e-4 is 30 times the largest rounding error measured, so it is on the safe side.
- A card that is missing, refuses the model, has too little memory or fails during the run: one sentence, then the processor. The last two were tried with simulated failures only (`ECCE_GPU_HOST_MEMORY`, bytes, and `ECCE_GPU_HOST_FAILS`, the number of the launch that fails). With `auto` a missing driver is not mentioned.
- The output names the place (`Computed on:`) and at the end the time per structure, the place and the precision. When an optimisation is to end in double precision, the line `Precision:` in the head says so. D3 is added on the processor.
- `ECCE_ML_CARD_ON_PROCESSOR=1` puts the card's kernels on the processor, for tests of the driver.
