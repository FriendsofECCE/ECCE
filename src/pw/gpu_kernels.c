/* Kernels of ECCE-PW for the card (src/gpu/kernel.h). */
#include "kernel.h"
#include "gpu_fft_args.h"
#include "gpu_band_args.h"
#include "gemm_kernel.h"
GPU_DECLARE(pw_fft, FftArgs)

typedef struct { float x, y; } F2;
GPU_INLINE F2 f2(float x, float y) { F2 z = {x, y}; return z; }
GPU_INLINE F2 add(F2 a, F2 b) { return f2(a.x + b.x, a.y + b.y); }
GPU_INLINE F2 sub(F2 a, F2 b) { return f2(a.x - b.x, a.y - b.y); }
GPU_INLINE F2 mul(F2 a, F2 b) { return f2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }
GPU_INLINE F2 turn(F2 a, float s) { return f2(-s * a.y, s * a.x); }   /* times s i */

/* An odd length r: the pairs v[j], v[r-j] with cos and sin of 2 pi j / r. */
GPU_INLINE void odd(F2* v, int r, const float* c, const float* s, float sign) {
  F2 even[4], anti[4], out[7];
  const int half = r / 2;
  GPU_UNROLL for (int j = 1; j <= half; ++j) { even[j] = add(v[j], v[r - j]); anti[j] = sub(v[j], v[r - j]); }
  out[0] = v[0];
  GPU_UNROLL for (int j = 1; j <= half; ++j) out[0] = add(out[0], even[j]);
  GPU_UNROLL for (int k = 1; k <= half; ++k) {
    F2 p = v[0], q = f2(0, 0);
    GPU_UNROLL for (int j = 1; j <= half; ++j) {
      const int a = j * k % r;
      p.x += c[a] * even[j].x; p.y += c[a] * even[j].y;
      q.x += s[a] * anti[j].x; q.y += s[a] * anti[j].y;
    }
    q = turn(q, sign);
    out[k] = add(p, q); out[r - k] = sub(p, q);
  }
  GPU_UNROLL for (int j = 0; j < r; ++j) v[j] = out[j];
}
GPU_INLINE void four(F2* a, F2* b, F2* c, F2* d, float sign) {
  const F2 p = add(*a, *c), q = sub(*a, *c), r = add(*b, *d), s = turn(sub(*b, *d), sign);
  *a = add(p, r); *b = add(q, s); *c = sub(p, r); *d = sub(q, s);
}
GPU_INLINE void butterfly(F2* v, int r, float sign) {
  if (r == 2) { const F2 a = v[0]; v[0] = add(a, v[1]); v[1] = sub(a, v[1]); }
  else if (r == 3) {
    const float c[3] = {1.f, -0.5f, -0.5f}, s[3] = {0.f, 0.866025404f, -0.866025404f};
    odd(v, 3, c, s, sign);
  } else if (r == 4) four(v, v + 1, v + 2, v + 3, sign);
  else if (r == 5) {
    const float c[5] = {1.f, 0.309016994f, -0.809016994f, -0.809016994f, 0.309016994f}, s[5] = {0.f, 0.951056516f, 0.587785252f, -0.587785252f, -0.951056516f};
    odd(v, 5, c, s, sign);
  } else if (r == 7) {
    const float c[7] = {1.f, 0.623489802f, -0.222520934f, -0.900968868f, -0.900968868f, -0.222520934f, 0.623489802f};
    const float s[7] = {0.f, 0.781831482f, 0.974927912f, 0.433883739f, -0.433883739f, -0.974927912f, -0.781831482f};
    odd(v, 7, c, s, sign);
  }
}

/* One stage for one thread: from "from" to "to" (Stockham: the order comes out right). */
GPU_INLINE void stage(GPU_LOCAL const F2* from, GPU_LOCAL F2* to, const F2* twiddle, int n, int r, int done, float sign, int t, int threads) {
  const int m = n / r;
  for (int u = t; u < m * FFT_LINES; u += threads) {
    const int line = u % FFT_LINES, j = u / FFT_LINES, inner = j % done;
    F2 v[7];
    GPU_UNROLL for (int k = 0; k < r; ++k) { v[k].x = from[(j + k * m) * FFT_LINES + line].x; v[k].y = from[(j + k * m) * FFT_LINES + line].y; }
    if (done > 1) {
      const int step = inner * (n / (done * r));
      GPU_UNROLL for (int k = 1; k < r; ++k) { const F2 w = twiddle[k * step]; v[k] = mul(v[k], f2(w.x, sign * w.y)); }
    }
    butterfly(v, r, sign);
    const int at = (j - inner) * r + inner;
    GPU_UNROLL for (int k = 0; k < r; ++k) { to[(at + k * done) * FFT_LINES + line].x = v[k].x; to[(at + k * done) * FFT_LINES + line].y = v[k].y; }
  }
}

GPU_KERNEL(pw_fft, FftArgs) {
  GPU_SHARED F2 s[2][FFT_LONGEST * FFT_LINES];
  F2* const f = (F2*)a.f;
  GPU_THREADS(t) for (int u = t; u < a.n * FFT_LINES; u += threads) {
    const int q = block * FFT_LINES + u % FFT_LINES;
    if (q >= a.lines) continue;
    const F2 z = f[(q / a.stride) * a.stride * a.n + q % a.stride + (u / FFT_LINES) * a.stride];
    s[0][u].x = z.x; s[0][u].y = z.y;
  }
  int done = 1;
  for (int p = 0; p < a.radices; ++p) {
    const int r = a.radix[p];
    GPU_THREADS(t) {
      GPU_LOCAL const F2* from = s[p & 1];
      GPU_LOCAL F2* to = s[(p + 1) & 1];
      const F2* w = (const F2*)a.twiddle;
      switch (r) {
        case 2: stage(from, to, w, a.n, 2, done, a.sign, t, threads); break;
        case 3: stage(from, to, w, a.n, 3, done, a.sign, t, threads); break;
        case 4: stage(from, to, w, a.n, 4, done, a.sign, t, threads); break;
        case 5: stage(from, to, w, a.n, 5, done, a.sign, t, threads); break;
        default: stage(from, to, w, a.n, 7, done, a.sign, t, threads); break;
      }
    }
    done *= r;
  }
  GPU_THREADS(t) for (int u = t; u < a.n * FFT_LINES; u += threads) {
    const int q = block * FFT_LINES + u % FFT_LINES;
    if (q >= a.lines) continue;
    const F2 z = {s[a.radices & 1][u].x * a.factor, s[a.radices & 1][u].y * a.factor};
    f[(q / a.stride) * a.stride * a.n + q % a.stride + (u / FFT_LINES) * a.stride] = z;
  }
}

/* H on bands (gpu_band_args.h).  Lines of zeros are neither read nor written,
   and the transforms along the first axis there and back are one kernel, so a
   band costs about a third of two whole transforms in traffic to the memory. */
GPU_INLINE int transform(const BandArgs* a, GPU_LOCAL F2* s, int longest, float sign, int half, int threads) {
  int done = 1;
  for (int p = 0; p < a->radices; ++p) {
    const int r = a->radix[p];
    GPU_THREADS(t) {
      GPU_LOCAL const F2* from = s + (half ? longest * FFT_LINES : 0);
      GPU_LOCAL F2* to = s + (half ? 0 : longest * FFT_LINES);
      const F2* w = (const F2*)a->twiddle;
      switch (r) {
        case 2: stage(from, to, w, a->n, 2, done, sign, t, threads); break;
        case 3: stage(from, to, w, a->n, 3, done, sign, t, threads); break;
        case 4: stage(from, to, w, a->n, 4, done, sign, t, threads); break;
        case 5: stage(from, to, w, a->n, 5, done, sign, t, threads); break;
        default: stage(from, to, w, a->n, 7, done, sign, t, threads); break;
      }
    }
    done *= r;
    half ^= 1;
  }
  return half;
}
#define PUT(at, z) { const F2 put = z; s[at].x = put.x; s[at].y = put.y; }
#define EACH_POINT for (int u = t; u < a->n * FFT_LINES; u += threads)

/* Plane waves -> sticks. */
GPU_INLINE void band_in(const BandArgs* a, GPU_LOCAL F2* s, int longest, int block, int threads) {
  GPU_THREADS(t) EACH_POINT {
    const int q = block * FFT_LINES + u % FFT_LINES, k = u / FFT_LINES;
    F2 z = {0, 0};
    if (q < a->bands * a->count) {
      const int g = a->wave[q % a->count * a->n2 + k];
      if (g >= 0) z = ((const F2*)a->psi)[(long long)(q / a->count) * a->ld + g];
    }
    PUT(u, z)
  }
  const int half = transform(a, s, longest, 1.f, 0, threads) * longest * FFT_LINES;
  GPU_THREADS(t) EACH_POINT {
    const int q = block * FFT_LINES + u % FFT_LINES, k = u / FFT_LINES;
    if (q < a->bands * a->count) { const F2 z = {s[half + u].x, s[half + u].y}; ((F2*)a->sticks)[(long long)q * a->n2 + k] = z; }
  }
}
/* Sticks <-> planes; back = 1 from planes to sticks. */
GPU_INLINE void band_plane(const BandArgs* a, GPU_LOCAL F2* s, int longest, int back, int block, int threads) {
  const int each = a->planes * a->n2;   /* lines of one band */
  GPU_THREADS(t) EACH_POINT {
    const int q = block * FFT_LINES + u % FFT_LINES, j = u / FFT_LINES;
    F2 z = {0, 0};
    if (q < a->bands * each) {
      const int b = q / each, p = q % each / a->n2, k = q % a->n2;
      if (back) z = ((const F2*)a->box)[((long long)(b * a->planes + p) * a->n1 + j) * a->n2 + k];
      else {
        const int c = a->stick[p * a->n1 + j];
        if (c >= 0) z = ((const F2*)a->sticks)[(long long)(b * a->count + c) * a->n2 + k];
      }
    }
    PUT(u, z)
  }
  const int half = transform(a, s, longest, back ? -1.f : 1.f, 0, threads) * longest * FFT_LINES;
  GPU_THREADS(t) EACH_POINT {
    const int q = block * FFT_LINES + u % FFT_LINES, j = u / FFT_LINES;
    if (q >= a->bands * each) continue;
    const int b = q / each, p = q % each / a->n2, k = q % a->n2;
    const F2 z = {s[half + u].x, s[half + u].y};
    if (!back) ((F2*)a->box)[((long long)(b * a->planes + p) * a->n1 + j) * a->n2 + k] = z;
    else {
      const int c = a->stick[p * a->n1 + j];
      if (c >= 0) ((F2*)a->sticks)[(long long)(b * a->count + c) * a->n2 + k] = z;
    }
  }
}
GPU_INLINE void load_box(const BandArgs* a, GPU_LOCAL F2* s, int band, int first, int t, int threads) {
  const int each = a->n1 * a->n2, down = a->n0 - a->planes;
  EACH_POINT {
    const int q = first + u % FFT_LINES, i = u / FFT_LINES, p = i < a->up ? i : i - down;
    F2 z = {0, 0};
    if (q < each && p >= 0 && (i < a->up || p >= a->up)) z = ((const F2*)a->box)[(long long)(band * a->planes + p) * each + q];
    PUT(u, z)
  }
}
/* Planes -> grid, times V, and back. */
GPU_INLINE void band_v(const BandArgs* a, GPU_LOCAL F2* s, int longest, int block, int threads) {
  const int each = a->n1 * a->n2, blocks = (each + FFT_LINES - 1) / FFT_LINES, band = block / blocks, first = block % blocks * FFT_LINES;
  GPU_THREADS(t) load_box(a, s, band, first, t, threads);
  int half = transform(a, s, longest, 1.f, 0, threads);
  GPU_THREADS(t) EACH_POINT {
    const int q = first + u % FFT_LINES, at = half * longest * FFT_LINES + u;
    const float v = q < each ? a->v[(long long)(u / FFT_LINES) * each + q] * a->factor : 0.f;
    s[at].x *= v; s[at].y *= v;
  }
  half = transform(a, s, longest, -1.f, half, threads);
  GPU_THREADS(t) EACH_POINT {
    const int q = first + u % FFT_LINES, i = u / FFT_LINES, p = i < a->up ? i : i - (a->n0 - a->planes), at = half * longest * FFT_LINES + u;
    if (q >= each || (i >= a->up && p < a->up)) continue;
    const F2 z = {s[at].x, s[at].y};
    ((F2*)a->box)[(long long)(band * a->planes + p) * each + q] = z;
  }
}
/* Planes -> grid; adds weight |psi|^2 over all bands to "out". */
GPU_INLINE void band_density(const BandArgs* a, GPU_LOCAL F2* s, GPU_LOCAL float* sum, int longest, int block, int threads) {
  const int each = a->n1 * a->n2, first = block * FFT_LINES;
  GPU_THREADS(t) EACH_POINT sum[u] = 0;
  for (int b = 0; b < a->bands; ++b) {
    GPU_THREADS(t) load_box(a, s, b, first, t, threads);
    const int half = transform(a, s, longest, 1.f, 0, threads) * longest * FFT_LINES;
    GPU_THREADS(t) { const float w = a->weights[b]; EACH_POINT sum[u] += w * (s[half + u].x * s[half + u].x + s[half + u].y * s[half + u].y); }
  }
  GPU_THREADS(t) EACH_POINT if (first + u % FFT_LINES < each) a->out[(long long)(u / FFT_LINES) * each + first + u % FFT_LINES] += sum[u];
}
/* Sticks -> plane waves, plus the kinetic part. */
GPU_INLINE void band_out(const BandArgs* a, GPU_LOCAL F2* s, int longest, int block, int threads) {
  GPU_THREADS(t) EACH_POINT {
    const int q = block * FFT_LINES + u % FFT_LINES, k = u / FFT_LINES;
    F2 z = {0, 0};
    if (q < a->bands * a->count) z = ((const F2*)a->sticks)[(long long)q * a->n2 + k];
    PUT(u, z)
  }
  const int half = transform(a, s, longest, -1.f, 0, threads) * longest * FFT_LINES;
  GPU_THREADS(t) EACH_POINT {
    const int q = block * FFT_LINES + u % FFT_LINES, k = u / FFT_LINES;
    if (q >= a->bands * a->count) continue;
    const int g = a->wave[q % a->count * a->n2 + k];
    if (g < 0) continue;
    const long long at = (long long)(q / a->count) * a->ld + g;
    const F2 x = ((const F2*)a->psi)[at];
    const F2 z = {s[half + u].x + a->kinetic[g] * x.x, s[half + u].y + a->kinetic[g] * x.y};
    ((F2*)a->out)[at] = z;
  }
}
/* The shared memory is reserved for the longest line, and decides how many
   blocks a multiprocessor holds: hence three sizes. */
#define BAND_KERNELS(L) \
  GPU_DECLARE(pw_in_##L, BandArgs) GPU_DECLARE(pw_up_##L, BandArgs) GPU_DECLARE(pw_v_##L, BandArgs) \
  GPU_DECLARE(pw_down_##L, BandArgs) GPU_DECLARE(pw_out_##L, BandArgs) GPU_DECLARE(pw_rho_##L, BandArgs) \
  GPU_KERNEL(pw_in_##L, BandArgs) { GPU_SHARED F2 s[2 * L * FFT_LINES]; band_in(&a, s, L, block, threads); } \
  GPU_KERNEL(pw_up_##L, BandArgs) { GPU_SHARED F2 s[2 * L * FFT_LINES]; band_plane(&a, s, L, 0, block, threads); } \
  GPU_KERNEL(pw_v_##L, BandArgs) { GPU_SHARED F2 s[2 * L * FFT_LINES]; band_v(&a, s, L, block, threads); } \
  GPU_KERNEL(pw_down_##L, BandArgs) { GPU_SHARED F2 s[2 * L * FFT_LINES]; band_plane(&a, s, L, 1, block, threads); } \
  GPU_KERNEL(pw_out_##L, BandArgs) { GPU_SHARED F2 s[2 * L * FFT_LINES]; band_out(&a, s, L, block, threads); } \
  GPU_KERNEL(pw_rho_##L, BandArgs) { GPU_SHARED F2 s[2 * L * FFT_LINES]; GPU_SHARED float sum[L * FFT_LINES]; band_density(&a, s, sum, L, block, threads); }
BAND_KERNELS(64)
BAND_KERNELS(128)
BAND_KERNELS(256)

/* A^T X in pieces of the inner dimension, one result per piece: a few bands
   alone would keep one multiprocessor busy, and shorter sums round less. */
GPU_DECLARE(pw_gemm_pieces, PieceArgs)
GPU_KERNEL(pw_gemm_pieces, PieceArgs) {
  GemmArgs g = a.g;
  const int p = block / a.per, left = g.k - p * a.piece;
  g.A += (long long)p * a.piece; g.X += (long long)p * a.piece;
  g.Y += (long long)p * g.ldy * g.groups;
  g.k = left < a.piece ? left : a.piece;
  gpu_gemm_body(g, block % a.per, threads);
}
GPU_DECLARE(pw_sum, SumArgs)
GPU_KERNEL(pw_sum, SumArgs) {
  GPU_THREADS(t) for (int i = block * 1024 + t; i < (block + 1) * 1024 && i < a.n; i += threads) {
    float v = 0;
    for (int p = 0; p < a.pieces; ++p) v += a.x[(long long)p * a.n + i];
    a.out[i] = a.sign * v;
  }
}
/* Each column x becomes two, x and i x: with real numbers, A^H X and A U are
   then one real matrix product each. */
GPU_DECLARE(pw_double, VectorArgs)
GPU_KERNEL(pw_double, VectorArgs) {
  const int parts = (a.n + CHUNK - 1) / CHUNK, col = block / parts, first = block % parts * CHUNK;
  GPU_THREADS(t) for (int i = t; i < CHUNK; i += threads) if (first + i < a.n) {
    const F2 z = ((const F2*)a.x)[(long long)(a.list ? a.list[col] : col) * a.ldx + first + i], iz = {-z.y, z.x};
    F2* to = (F2*)a.out + 2LL * col * a.ldout + first + i;
    to[0] = z; to[a.ldout] = iz;
  }
}
GPU_INLINE float total(GPU_LOCAL float* s) { float v = 0; for (int i = 0; i < 128; ++i) v += s[i]; return v; }
/* out = x - e y, and |out|^2 of each block. */
GPU_DECLARE(pw_residual, VectorArgs)
GPU_KERNEL(pw_residual, VectorArgs) {
  GPU_SHARED float s[128];
  const int parts = (a.n + CHUNK - 1) / CHUNK, col = block / parts, first = block % parts * CHUNK;
  GPU_THREADS(t) {
    float v = 0;
    for (int i = t; i < CHUNK; i += 128) if (first + i < a.n) {
      const long long at = (long long)col * a.ldx + first + i;
      const F2 x = ((const F2*)a.x)[at], y = ((const F2*)a.y)[at], r = {x.x - a.e[col] * y.x, x.y - a.e[col] * y.y};
      ((F2*)a.out)[at] = r;
      v += r.x * r.x + r.y * r.y;
    }
    s[t] = v;
  }
  GPU_THREADS(t) if (t == 0) a.sums[block] = total(s);
}
/* Sum of diagonal |x|^2 of each block. */
GPU_DECLARE(pw_weigh, VectorArgs)
GPU_KERNEL(pw_weigh, VectorArgs) {
  GPU_SHARED float s[128];
  const int parts = (a.n + CHUNK - 1) / CHUNK, col = block / parts, first = block % parts * CHUNK;
  GPU_THREADS(t) {
    float v = 0;
    for (int i = t; i < CHUNK; i += 128) if (first + i < a.n) {
      const F2 x = ((const F2*)a.x)[(long long)col * a.ldx + first + i];
      v += a.diagonal[first + i] * (x.x * x.x + x.y * x.y);
    }
    s[t] = v;
  }
  GPU_THREADS(t) if (t == 0) a.sums[block] = total(s);
}
GPU_INLINE float root(float x) {
#ifdef __NVPTX__
  return __nvvm_sqrt_rn_f(x);
#else
  return __builtin_sqrtf(x);
#endif
}
/* The preconditioner of davidson.cpp on the columns "list" of x. */
GPU_DECLARE(pw_precondition, VectorArgs)
GPU_KERNEL(pw_precondition, VectorArgs) {
  const int parts = (a.n + CHUNK - 1) / CHUNK, col = block / parts, first = block % parts * CHUNK;
  GPU_THREADS(t) for (int i = t; i < CHUNK; i += threads) if (first + i < a.n) {
    const F2 z = ((const F2*)a.x)[(long long)a.list[col] * a.ldx + first + i];
    const float d = 2.f * (a.diagonal[first + i] - a.e[a.list[col]]), q = 2.f / (1.f + d + root(1.f + (d - 1.f) * (d - 1.f)));
    const F2 r = {z.x * q, z.y * q};
    ((F2*)a.out)[(long long)col * a.ldout + first + i] = r;
  }
}
