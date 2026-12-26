/* Y = A X, A^T X, or added to Y.  X and Y are rows of columns in groups of w
   (the 2l+1 components of one atom), a group every sx or sy columns; "list"
   names the groups.  A block makes GEMM_ROWS x GEMM_COLS numbers,
   GEMM_TI x GEMM_TJ per thread, over GEMM_DEPTH of the inner dimension at a time. */
#ifndef ECCE_GPU_GEMM_H
#define ECCE_GPU_GEMM_H
typedef struct {
  const float *A, *X;
  float* Y;
  const int* list;            /* null: groups 0, 1, 2, ... */
  int m, k, w, groups;        /* Y is m x (groups * w), the inner dimension k */
  int lda, ldx, ldy, sx, sy;
  int trans, add;
} GemmArgs;
#define GEMM_ROWS 128
#define GEMM_COLS 64
#define GEMM_TI 8
#define GEMM_TJ 8
#define GEMM_DEPTH 16
#define GEMM_THREADS (GEMM_ROWS / GEMM_TI * (GEMM_COLS / GEMM_TJ))
#define GEMM_BLOCKS(m, n) (((m) + GEMM_ROWS - 1) / GEMM_ROWS * (((n) + GEMM_COLS - 1) / GEMM_COLS))
#endif
