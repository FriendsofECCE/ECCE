#ifndef ECCE_PW_GPU_FFT_ARGS_H
#define ECCE_PW_GPU_FFT_ARGS_H
#define FFT_LINES 8        /* lines of one block */
#define FFT_LONGEST 256    /* points of a line */
#define FFT_THREADS 256
/* Transforms along one axis, in place: "lines" lines of n points, stride apart;
   twiddle holds exp(2 pi i j / n), j < n, as pairs; sign is +1 or -1. */
typedef struct { float* f; const float* twiddle; int lines, n, stride, radices; int radix[8]; float sign, factor; } FftArgs;
#endif
