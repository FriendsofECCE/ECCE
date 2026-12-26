/* Kernels of the self-test: a sum and a matrix product. */
#include "gemm_kernel.h"
#include "selftest_args.h"
GPU_DECLARE(gpu_sum, SumArgs)
/* Out: one partial sum per block of 1024 numbers. */
GPU_KERNEL(gpu_sum, SumArgs) {
  GPU_SHARED float s[64];
  GPU_THREADS(t) {
    float v = 0;
    for (int i = t; i < 1024; i += 64) if (block * 1024 + i < a.n) v += a.x[block * 1024 + i];
    s[t] = v;
  }
  GPU_THREADS(t) if (t == 0) { float v = 0; for (int i = 0; i < 64; ++i) v += s[i]; a.out[block] = v; }
}
