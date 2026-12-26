/* Arguments of the kernels that apply H to a block of bands (gpu_bands.cpp).
   Numbers are single precision; complex ones are pairs. */
#ifndef ECCE_PW_GPU_BAND_ARGS_H
#define ECCE_PW_GPU_BAND_ARGS_H
#include "gemm.h"
#define BAND_LINES 8
/* A band on its way to the grid.  "Sticks" are the lines along the last axis
   that hold plane waves: sticks x n2 points.  "Planes" are the filled indices
   of the first axis, 0 .. up-1 and then the negative ones: planes x n1 x n2. */
typedef struct {
  const float *psi, *kinetic, *v, *weights, *twiddle;
  float *sticks, *box, *out;
  const int* wave;            /* sticks x n2: the plane wave there, or -1 */
  const int* stick;           /* planes x n1: the stick there, or -1 */
  const int* place;           /* of each stick: plane * n1 + j */
  int bands, ld, count, planes, up, n0, n1, n2;
  int n, radices, radix[8];   /* of the transform of this launch */
  float factor;
} BandArgs;
/* Work on vectors, 512 plane waves of one band per block. */
#define CHUNK 512
typedef struct {
  const float *x, *y, *e, *diagonal;
  const int* list;            /* columns of x; null: all */
  float *out, *sums;
  int n, ldx, ldout;
} VectorArgs;
typedef struct { GemmArgs g; int piece, per; } PieceArgs;
typedef struct { const float* x; float* out; int n, pieces; float sign; } SumArgs;
#endif
