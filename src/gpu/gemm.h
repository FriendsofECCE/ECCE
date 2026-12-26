/* Y = A X, A^T X, or added to Y.  X and Y are rows of columns in groups of w
   (the 2l+1 components of one atom), a group every sx or sy columns; "list"
   names the groups.  128 threads make 32 x 64 numbers per block, 4 x 4 each. */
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
#define GEMM_THREADS 128
#endif
