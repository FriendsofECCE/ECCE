# ECCE-ML on an NVIDIA graphics card

Status: the layer `src/gpu` and its self-test exist. The kernels of the MACE evaluator, the setting and the panel do not exist yet; this page is their design.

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

## Expected gain (an estimate, not measured)
At 2000 atoms an evaluation has roughly 130 billion operations, nearly all in `gpu_gemm`, and moves about 7 GB through the card's memory. A card with 6.8 TFlop/s and 168 GB/s needs 40 ms at half its peak and 45 ms for the memory: 60 to 90 ms, against 210 ms with 16 threads and 1.7 s with one. Below about 100 atoms the launches and copies cost as much as they save.
To check next: the hidden layer has 64 functions of the distance alone. If their rank is near 20 at single precision, a smaller basis cuts the main cost to a third, on the processor too.

## Precision
Single precision in the kernels, double for energy and forces (above). To be stated here once the kernels exist: the largest error of energy per atom and of a force against the double-precision evaluator. Setting: Auto, CPU, Graphics card. Auto takes the card for dynamics and for optimisations above a size to be measured; the last steps go to the processor in double precision when the asked convergence is below ten times that error.
