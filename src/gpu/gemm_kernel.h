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
/* The hot loop of every matrix product: acc += sa * sx for one tile.  Two
   things make it fast: the tile stays in registers, so that 16 numbers from
   the shared memory (128 bytes per clock and multiprocessor) feed 64
   multiply-adds, and the loop over the depth is unrolled to constant
   addresses. */
GPU_INLINE void gemm_tile(const GPU_LOCAL float* sa, int lda, const GPU_LOCAL float* sx, int ldx, float* acc) {
  GPU_UNROLL for (int p = 0; p < GEMM_DEPTH; ++p) {
    float v[GEMM_TI], x[GEMM_TJ];
    GPU_UNROLL for (int i = 0; i < GEMM_TI; ++i) v[i] = sa[p * lda + i];
    GPU_UNROLL for (int j = 0; j < GEMM_TJ; ++j) x[j] = sx[p * ldx + j];
    GPU_UNROLL for (int j = 0; j < GEMM_TJ; ++j)
      GPU_UNROLL for (int i = 0; i < GEMM_TI; ++i) acc[j * GEMM_TI + i] += v[i] * x[j];
  }
}
/* A row of GEMM_DEPTH x width numbers into the shared memory, thread t the
   column t % width.  Eight loads are on their way at a time: one by one, each
   would be waited for, some 500 clocks. */
#define GEMM_FILL(to, width, value) \
  for (int p1 = t / (width); p1 < GEMM_DEPTH; p1 += 8 * GEMM_STEP(width)) { \
    float got[8]; \
    GPU_UNROLL for (int u = 0; u < 8; ++u) { const int p = p1 + u * GEMM_STEP(width); got[u] = p < GEMM_DEPTH ? (value) : 0.f; } \
    GPU_UNROLL for (int u = 0; u < 8; ++u) { const int p = p1 + u * GEMM_STEP(width); if (p < GEMM_DEPTH) to[p * (width) + t % (width)] = got[u]; } \
  }
#define GEMM_STEP(width) ((GEMM_THREADS + (width) - 1) / (width))
GPU_KERNEL(gpu_gemm, GemmArgs) {
  GPU_SHARED float sa[GEMM_DEPTH * GEMM_ROWS];
  GPU_SHARED float sx[GEMM_DEPTH * GEMM_COLS];
  GPU_PRIVATE(float, acc, GEMM_TI * GEMM_TJ);
  const int n = a.w * a.groups, rows = (a.m + GEMM_ROWS - 1) / GEMM_ROWS, row = block % rows * GEMM_ROWS, col = block / rows * GEMM_COLS;
  const int wide = GEMM_ROWS / GEMM_TI;
  GPU_THREADS(t) { GPU_UNROLL for (int i = 0; i < GEMM_TI * GEMM_TJ; ++i) GPU_P(acc, t)[i] = 0; }
  for (int p0 = 0; p0 < a.k; p0 += GEMM_DEPTH) {
    GPU_THREADS(t) {
      const int i = row + t % GEMM_ROWS, q = col + t % GEMM_COLS;
      const float* v = i >= a.m ? 0 : a.trans ? a.A + (long long)i * a.lda + p0 : a.A + (long long)p0 * a.lda + i;
      const long long step = a.trans ? 1 : a.lda;
      GEMM_FILL(sa, GEMM_ROWS, v && p0 + p < a.k ? v[p * step] : 0.f)
      const float* x = p0 < a.k && q < n ? a.X + gemm_column(&a, q, a.sx, a.ldx) + p0 : 0;
      GEMM_FILL(sx, GEMM_COLS, x && p0 + p < a.k ? x[p] : 0.f)
    }
    GPU_THREADS(t) gemm_tile(sa + t % wide * GEMM_TI, GEMM_ROWS, sx + t / wide * GEMM_TJ, GEMM_COLS, GPU_P(acc, t));
  }
  GPU_THREADS(t) {
    const int ti = row + t % wide * GEMM_TI, tj = col + t / wide * GEMM_TJ;
    /* Unrolled as well: a variable index would put the tile into memory.
       Four numbers per store where the addresses allow it: single ones reach
       the memory as parts of its 32-byte sectors, at a third of its speed. */
    const int fours = ((a.m | a.ldy) & 3) == 0 && ((unsigned long long)a.Y & 15) == 0 && ti + GEMM_TI <= a.m;
    GPU_UNROLL for (int j = 0; j < GEMM_TJ; ++j) {
      if (tj + j >= n) continue;
      float* y = a.Y + gemm_column(&a, tj + j, a.sy, a.ldy);
      if (fours) {
        float* z = (float*)__builtin_assume_aligned(y + ti, 16);
        GPU_UNROLL for (int i = 0; i < GEMM_TI; ++i) GPU_P(acc, t)[j * GEMM_TI + i] += a.add ? z[i] : 0.f;
        GPU_UNROLL for (int i = 0; i < GEMM_TI; ++i) z[i] = GPU_P(acc, t)[j * GEMM_TI + i];
      } else GPU_UNROLL for (int i = 0; i < GEMM_TI; ++i) if (ti + i < a.m) y[ti + i] = (a.add ? y[ti + i] : 0.f) + GPU_P(acc, t)[j * GEMM_TI + i];
    }
  }
}
