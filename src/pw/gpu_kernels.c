/* Kernels of ECCE-PW for the card (src/gpu/kernel.h). */
#include "kernel.h"
#include "gpu_fft_args.h"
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
