/* The body of gemm.h, included by a kernel source. */
#include "kernel.h"
#include "gemm.h"
GPU_INLINE long long gemm_column(const GemmArgs* a, int q, int stride, int ld) {
  int g = a->w == 1 ? q : q / a->w;
  const int l = q - g * a->w;
  if (a->list) g = a->list[g];
  return ((long long)g * stride + l) * ld;
}
GPU_DECLARE(gpu_gemm, GemmArgs)
GPU_KERNEL(gpu_gemm, GemmArgs) {
  GPU_SHARED float sa[32 * 32];
  GPU_SHARED float sx[64 * 32];
  GPU_PRIVATE(float, acc, 16);
  const int n = a.w * a.groups, rows = (a.m + 31) / 32, row = block % rows * 32, col = block / rows * 64;
  GPU_THREADS(t) { GPU_UNROLL for (int i = 0; i < 16; ++i) GPU_P(acc, t)[i] = 0; }
  for (int p0 = 0; p0 < a.k; p0 += 32) {
    const int kn = a.k - p0 < 32 ? a.k - p0 : 32;
    GPU_THREADS(t) {
      for (int e = t; e < kn * 32; e += GEMM_THREADS) {
        const int i = row + (e & 31), p = p0 + (e >> 5);
        sa[e] = i < a.m ? (a.trans ? a.A[(long long)i * a.lda + p] : a.A[(long long)p * a.lda + i]) : 0.f;
      }
      const int q = col + (t & 63);
      const float* x = q < n ? a.X + gemm_column(&a, q, a.sx, a.ldx) + p0 : 0;
      for (int p = t >> 6; p < kn; p += 2) sx[p * 64 + (t & 63)] = x ? x[p] : 0.f;
    }
    GPU_THREADS(t) {
      const int ti = (t & 7) * 4, tj = (t >> 3) * 4;
      float* y = GPU_P(acc, t);
      for (int p = 0; p < kn; ++p) {
        float v[4];
        GPU_UNROLL for (int i = 0; i < 4; ++i) v[i] = sa[p * 32 + ti + i];
        GPU_UNROLL for (int j = 0; j < 4; ++j) {
          const float x = sx[p * 64 + tj + j];
          GPU_UNROLL for (int i = 0; i < 4; ++i) y[j * 4 + i] += v[i] * x;
        }
      }
    }
  }
  GPU_THREADS(t) {
    const int ti = row + (t & 7) * 4, tj = col + (t >> 3) * 4;
    for (int j = 0; j < 4 && tj + j < n; ++j) {
      float* y = a.Y + gemm_column(&a, tj + j, a.sy, a.ldy);
      for (int i = 0; i < 4 && ti + i < a.m; ++i) y[ti + i] = (a.add ? y[ti + i] : 0.f) + GPU_P(acc, t)[j * 4 + i];
    }
  }
}
