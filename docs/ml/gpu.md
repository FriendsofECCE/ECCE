# ECCE-ML on an NVIDIA graphics card

Status: the layer `src/gpu` and its self-test exist, and the self-test passes on a card. The kernels of the MACE evaluator, the setting and the panel do not exist yet; this page is their design.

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
Arrays as in `evaluator.cpp`: channels run fastest, then (l, m), then atoms. Edges are sorted by receiving atom.
1. The processor makes, in double precision, the neighbour list, harmonics, radial basis, density factor and pair repulsion, and sends them in single precision (about 0.3 kB per edge).
2. `gpu_gemm` (exists, `src/gpu/gemm.h`): every matrix product. Its columns come in groups, so one kernel does the radial networks (w = 1) and the linear layers per l (w = 2l+1, a list of atoms for the matrices that depend on the element).
3. Still to write, `src/ml/gpu_kernels.c`: activation of the radial network with its derivative; coupling coefficients and their derivative per edge and path; `gather` (a block per atom and path, a thread per channel); `gatherBack` (a block per edge and l of the sender; the sum into the sender's gradient is atomic); `contract` and `contractBack` (a block per atom); scaling by the density factor.
4. The scalar features of each layer go to the processor (4 bytes x channels per atom), which computes the readout and the energy in double precision and sends the gradient back.
5. The card returns dE/dr of every edge (3 numbers). The processor adds them to forces and virial in double precision, so the forces sum to zero.

The path weights must be distinct per path, or `gatherBack` needs an atomic sum; otherwise the model stays on the processor.

## Memory
Kept for all atoms: hidden radial layers with derivative (about 1 kB per edge), geometry (0.4 kB per edge), features and messages (about 22 kB per atom): some 0.16 MB per atom at 100 neighbours, so about 25 000 atoms in 4.5 GB. The radial weights and their gradient (about 10 kB per edge) exist for one batch of atoms only, at most 32 000 edges (0.3 GB). The last layer goes forward and back in the same batch, so its weights are made once.

## Expected gain
Measured with `gpu-selftest card` on a GeForce RTX 3050 (6 GB, 2304 cores; at the 1.5 to 1.7 GHz it runs at, the peak is 6.8 to 7.7 TFlop/s). Multiply-adds were fused from the start. What each change brought, for 1280 x 64 x 4096 and for 1280 x 1024 x 2048, where the result is small beside the work:

| Change | 1280 x 64 x 4096 | 1280 x 1024 x 2048 |
|---|---|---|
| 8 x 8 numbers per thread, blocks of 128 x 64, unrolled, 16-byte loads from shared memory | 995 GFlop/s | 2180 |
| the result written 16 bytes at a time | 1410 | 2150 |
| 8 loads from the card's memory on their way at once | 1780 | 2900 |
| 16 of the inner dimension at a time instead of 32 | 2020 | 2960 |

Added to Y instead of written, the first shape is about a quarter slower. What limits it: for the first shape the memory, as 5 kB of result per edge take 0.10 of the 0.33 ms at the full 168 GB/s; hence no such array is written in the evaluator. For the second one shared memory, which gives 128 bytes per clock and multiprocessor only to loads of 8 bytes or more (16 threads per clock): with 8 x 8 numbers per thread the loads need as many clocks as the multiply-adds, so both would have to be busy all the time. Tiles of 16 x 8 or 8 x 12 need fewer loads, but the registers then hold fewer threads and it is slower. PTX for newer cards only (sm_70) gives 8 % more; sm_50 is kept.

Before that, with 4 x 4 numbers per thread, the figure was 970 GFlop/s (750 transposed).

Estimated from this: at 2000 atoms the products have about 115 billion operations, so 0.12 to 0.15 s, and with the other kernels and copies about 0.2 s. The processor needs 1.7 s with one thread, 0.27 s with 8 and 0.21 s with 16. **So this design as it stands gives little on this card against a desktop processor with 16 threads**; it frees the processor and helps a computer with few cores. A gain needs less work in the radial weights, before the other kernels are written:
- Make the weights of a path and sum them over the neighbours in one kernel, without writing the 5 kB per edge. This removes the memory traffic of the forward pass.
- First layer: the sender's features depend on its element only. Summing (hidden functions x harmonics) over the neighbours of one element first, and multiplying by the weights once per atom, removes most of its products (a quarter of all). It speeds up the processor as well.
- Tried, no use: 8 x 8 numbers per thread in place of 4 x 4 (760 GFlop/s). Fewer hidden functions: the singular values of the weights over all distances fall only to 1 % at 20 and 0.1 % at 40 of 64, so nothing can be left out at single precision.

## Precision
Single precision in the kernels, double for energy and forces (above). To be stated here once the kernels exist: the largest error of energy per atom and of a force against the double-precision evaluator. Setting: Auto, CPU, Graphics card. Auto takes the card for dynamics and for optimisations above a size to be measured; the last steps go to the processor in double precision when the asked convergence is below ten times that error.
