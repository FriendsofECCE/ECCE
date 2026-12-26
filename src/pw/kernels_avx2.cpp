// Compiled with -mavx2 -mfma; see kernels.hpp for what may not be included.
#include <immintrin.h>
#include "kernels.hpp"

namespace pw {
namespace {

using Index = std::ptrdiff_t;

template <class R> struct Vec;
template <> struct Vec<double> { using V = __m256d; };
template <> struct Vec<float> { using V = __m256; };
template <class R> constexpr Index kWidth = 32 / sizeof(R);

inline __m256d load(const double* p) { return _mm256_loadu_pd(p); }
inline __m256 load(const float* p) { return _mm256_loadu_ps(p); }
inline void store(double* p, __m256d v) { _mm256_storeu_pd(p, v); }
inline void store(float* p, __m256 v) { _mm256_storeu_ps(p, v); }
inline __m256d all(double x) { return _mm256_set1_pd(x); }
inline __m256 all(float x) { return _mm256_set1_ps(x); }
// a b + c, c - a b, a b - c
inline __m256d fma(__m256d a, __m256d b, __m256d c) { return _mm256_fmadd_pd(a, b, c); }
inline __m256 fma(__m256 a, __m256 b, __m256 c) { return _mm256_fmadd_ps(a, b, c); }
inline __m256d fnma(__m256d a, __m256d b, __m256d c) { return _mm256_fnmadd_pd(a, b, c); }
inline __m256 fnma(__m256 a, __m256 b, __m256 c) { return _mm256_fnmadd_ps(a, b, c); }
inline __m256d fms(__m256d a, __m256d b, __m256d c) { return _mm256_fmsub_pd(a, b, c); }
inline __m256 fms(__m256 a, __m256 b, __m256 c) { return _mm256_fmsub_ps(a, b, c); }

// Complex numbers in x, y to real and imaginary parts, and back. The order
// inside the vectors is not that of memory, but the same in re and im.
inline void split(__m256d x, __m256d y, __m256d& re, __m256d& im) { re = _mm256_unpacklo_pd(x, y); im = _mm256_unpackhi_pd(x, y); }
inline void split(__m256 x, __m256 y, __m256& re, __m256& im) { re = _mm256_shuffle_ps(x, y, 0x88); im = _mm256_shuffle_ps(x, y, 0xDD); }
inline void join(__m256d re, __m256d im, __m256d& x, __m256d& y) { x = _mm256_unpacklo_pd(re, im); y = _mm256_unpackhi_pd(re, im); }
inline void join(__m256 re, __m256 im, __m256& x, __m256& y) { x = _mm256_unpacklo_ps(re, im); y = _mm256_unpackhi_ps(re, im); }

// One vector's worth of complex numbers, zeros after the first `count`.
template <class R> void splitFrom(const R* p, Index count, typename Vec<R>::V& re, typename Vec<R>::V& im) {
  constexpr Index W = kWidth<R>;
  if (count >= W) return split(load(p), load(p + W), re, im);
  R t[2 * W] = {};
  for (Index i = 0; i < 2 * count; ++i) t[i] = p[i];
  split(load(t), load(t + W), re, im);
}

// Work space of one thread, shared by all kernels (none calls another).
constexpr Index kWork = 320 * 1024;
template <class R> R* work() {
  alignas(64) static thread_local unsigned char bytes[kWork];
  return reinterpret_cast<R*>(bytes);
}

// --- matrix products ---------------------------------------------------------

// out(NA x NB) += a^H x over kc vectors of split columns, `ld` reals apart.
template <class R, int NA, int NB>
void dots(Index kc, const R* a, const R* x, Index ld, R* out, Index ldo) {
  using V = typename Vec<R>::V;
  constexpr Index W = kWidth<R>;
  V re[NB][NA], im[NB][NA];
#pragma GCC unroll 3
  for (int j = 0; j < NB; ++j)
#pragma GCC unroll 3
    for (int i = 0; i < NA; ++i) re[j][i] = im[j][i] = all(R(0));
#pragma GCC unroll 1
  for (Index l = 0; l < kc; ++l) {
#pragma GCC unroll 3
    for (int j = 0; j < NB; ++j) {
      const V xr = load(x + j * ld + 2 * W * l), xi = load(x + j * ld + 2 * W * l + W);
#pragma GCC unroll 3
      for (int i = 0; i < NA; ++i) {
        const R* p = a + i * ld + 2 * W * l;
        re[j][i] = fma(xi, load(p + W), fma(xr, load(p), re[j][i]));
        im[j][i] = fnma(xr, load(p + W), fma(xi, load(p), im[j][i]));
      }
    }
  }
  for (int j = 0; j < NB; ++j)
    for (int i = 0; i < NA; ++i) {
      R r[W], q[W], sr = 0, si = 0;
      store(r, re[j][i]);
      store(q, im[j][i]);
      for (Index v = 0; v < W; ++v) { sr += r[v]; si += q[v]; }
      out[2 * (i + j * ldo)] += sr;
      out[2 * (i + j * ldo) + 1] += si;
    }
}

template <class R, int NB>
void dotColumns(Index m, Index kc, const R* a, const R* x, Index ld, R* out, Index ldo) {
  Index i = 0;
  for (; i + 3 <= m; i += 3) dots<R, 3, NB>(kc, a + i * ld, x, ld, out + 2 * i, ldo);
  if (m - i == 2) dots<R, 2, NB>(kc, a + i * ld, x, ld, out + 2 * i, ldo);
  if (m - i == 1) dots<R, 1, NB>(kc, a + i * ld, x, ld, out + 2 * i, ldo);
}

template <class R>
void splitColumns(Index rows, Index columns, const R* a, Index lda, R* out, Index ld) {
  constexpr Index W = kWidth<R>;
  typename Vec<R>::V re, im;
  for (Index c = 0; c < columns; ++c)
    for (Index l = 0; l < rows; l += W) {
      splitFrom<R>(a + 2 * (c * lda + l), rows - l, re, im);
      store(out + c * ld + 2 * l, re);
      store(out + c * ld + 2 * l + W, im);
    }
}

template <class R>
void adjointTimes(Index n, Index m, Index k, const std::complex<R>* a_, const std::complex<R>* x_, std::complex<R>* out_) {
  constexpr Index W = kWidth<R>, KC = 32 * 2 * W, MC = 24, NC = 12, LD = 2 * (KC + W);
  static_assert((MC + NC) * LD * Index(sizeof(R)) <= kWork, "work space");
  const R *a = reinterpret_cast<const R*>(a_), *x = reinterpret_cast<const R*>(x_);
  R *out = reinterpret_cast<R*>(out_), *pa = work<R>(), *px = pa + MC * LD;
  for (Index i = 0; i < 2 * m * k; ++i) out[i] = 0;
  for (Index l = 0; l < n; l += KC) {
    const Index rows = n - l < KC ? n - l : KC, kc = (rows + W - 1) / W;
    for (Index i = 0; i < m; i += MC) {
      const Index mc = m - i < MC ? m - i : MC;
      splitColumns<R>(rows, mc, a + 2 * (l + i * n), n, pa, LD);
      for (Index j0 = 0; j0 < k; j0 += NC) {
        const Index nc = k - j0 < NC ? k - j0 : NC;
        splitColumns<R>(rows, nc, x + 2 * (l + j0 * n), n, px, LD);
        Index j = 0;
        R* o = out + 2 * (i + j0 * m);
        for (; j + 2 <= nc; j += 2) dotColumns<R, 2>(mc, kc, pa, px + j * LD, LD, o + 2 * j * m, m);
        if (j < nc) dotColumns<R, 1>(mc, kc, pa, px + j * LD, LD, o + 2 * j * m, m);
      }
    }
  }
}

// out(rows x NR) += factor a b, a packed: 2 vectors of rows, their real parts first.
template <class R, int NR>
void tile(Index kc, Index rows, const R* a, const R* b, Index ldb, R factor, R* out, Index ldo) {
  using V = typename Vec<R>::V;
  constexpr Index W = kWidth<R>;
  V re[NR][2], im[NR][2];
#pragma GCC unroll 3
  for (int j = 0; j < NR; ++j) re[j][0] = re[j][1] = im[j][0] = im[j][1] = all(R(0));
#pragma GCC unroll 1
  for (Index l = 0; l < kc; ++l, a += 4 * W) {
#pragma GCC unroll 3
    for (int j = 0; j < NR; ++j) {
      const V br = all(b[2 * (l + j * ldb)]), bi = all(b[2 * (l + j * ldb) + 1]);
#pragma GCC unroll 2
      for (int v = 0; v < 2; ++v) {
        re[j][v] = fnma(bi, load(a + (2 + v) * W), fma(br, load(a + v * W), re[j][v]));
        im[j][v] = fma(bi, load(a + v * W), fma(br, load(a + (2 + v) * W), im[j][v]));
      }
    }
  }
  const V f = all(factor);
  for (int j = 0; j < NR; ++j) {
    R t[4 * W];
    R* to = rows >= 2 * W ? out + 2 * j * ldo : t;
    if (to == t) for (Index i = 0; i < 4 * W; ++i) t[i] = i < 2 * rows ? out[2 * j * ldo + i] : R(0);
    for (int v = 0; v < 2; ++v) {
      V x, y;
      join(re[j][v], im[j][v], x, y);
      store(to + 2 * v * W, fma(f, x, load(to + 2 * v * W)));
      store(to + (2 * v + 1) * W, fma(f, y, load(to + (2 * v + 1) * W)));
    }
    if (to == t) for (Index i = 0; i < 2 * rows; ++i) out[2 * j * ldo + i] = t[i];
  }
}

template <class R>
void addTimes(Index n, Index m, Index k, R factor, const std::complex<R>* a_, const std::complex<R>* b_, std::complex<R>* out_) {
  constexpr Index W = kWidth<R>, KC = 96, MC = 16 * W;
  static_assert(2 * KC * MC * Index(sizeof(R)) <= kWork, "work space");
  const R *a = reinterpret_cast<const R*>(a_), *b = reinterpret_cast<const R*>(b_);
  R *out = reinterpret_cast<R*>(out_), *pa = work<R>();
  for (Index l0 = 0; l0 < m; l0 += KC) {
    const Index kc = m - l0 < KC ? m - l0 : KC;
    for (Index i0 = 0; i0 < n; i0 += MC) {
      const Index mc = n - i0 < MC ? n - i0 : MC;
      for (Index i = 0; i < mc; i += 2 * W) {
        R* q = pa + 2 * i * kc;
        for (Index l = 0; l < kc; ++l, q += 4 * W)
          for (int v = 0; v < 2; ++v) {
            typename Vec<R>::V re, im;
            const Index left = mc - i - v * W;
            splitFrom<R>(a + 2 * (i0 + i + v * W + (l0 + l) * n), left > 0 ? left : 0, re, im);
            store(q + v * W, re);
            store(q + (2 + v) * W, im);
          }
      }
      for (Index j = 0; j < k; j += 3)
        for (Index i = 0; i < mc; i += 2 * W) {
          const R *p = pa + 2 * i * kc, *c = b + 2 * (l0 + j * m);
          R* o = out + 2 * (i0 + i + j * n);
          if (k - j >= 3) tile<R, 3>(kc, mc - i, p, c, m, factor, o, n);
          else if (k - j == 2) tile<R, 2>(kc, mc - i, p, c, m, factor, o, n);
          else tile<R, 1>(kc, mc - i, p, c, m, factor, o, n);
        }
    }
  }
}

template <class R>
void times(Index n, Index m, Index k, const std::complex<R>* a, const std::complex<R>* b, std::complex<R>* out) {
  R* o = reinterpret_cast<R*>(out);
  for (Index i = 0; i < 2 * n * k; ++i) o[i] = 0;
  addTimes<R>(n, m, k, R(1), a, b, out);
}

// --- Fourier transforms ------------------------------------------------------

template <class R> struct Pair { typename Vec<R>::V r, i; };
template <class R> inline Pair<R> operator+(Pair<R> a, Pair<R> b) { return {a.r + b.r, a.i + b.i}; }
template <class R> inline Pair<R> operator-(Pair<R> a, Pair<R> b) { return {a.r - b.r, a.i - b.i}; }
template <class R> inline Pair<R> scaled(Pair<R> a, R f) { return {a.r * all(f), a.i * all(f)}; }
template <class R> inline Pair<R> minusI(Pair<R> a) { return {a.i, all(R(0)) - a.r}; }  // -i a
template <class R> inline Pair<R> turned(Pair<R> a, const R* w) {
  const typename Vec<R>::V c = all(w[0]), s = all(w[1]);
  return {fms(a.r, c, a.i * s), fma(a.r, s, a.i * c)};
}

template <class R> inline void butterfly(const Pair<R> (&a)[2], Pair<R> (&b)[2]) {
  b[0] = a[0] + a[1];
  b[1] = a[0] - a[1];
}
template <class R> inline void butterfly(const Pair<R> (&a)[3], Pair<R> (&b)[3]) {
  const Pair<R> s = a[1] + a[2], c = a[0] - scaled(s, R(0.5)), d = minusI(scaled(a[1] - a[2], R(0.86602540378443864676)));
  b[0] = a[0] + s;
  b[1] = c + d;
  b[2] = c - d;
}
template <class R> inline void butterfly(const Pair<R> (&a)[4], Pair<R> (&b)[4]) {
  const Pair<R> s = a[0] + a[2], d = a[0] - a[2], t = a[1] + a[3], e = minusI(a[1] - a[3]);
  b[0] = s + t;
  b[1] = d + e;
  b[2] = s - t;
  b[3] = d - e;
}
template <class R> inline void butterfly(const Pair<R> (&a)[5], Pair<R> (&b)[5]) {
  const R c1 = R(0.30901699437494742410), c2 = R(-0.80901699437494742410), s1 = R(0.95105651629515357212), s2 = R(0.58778525229247312917);
  const Pair<R> p = a[1] + a[4], q = a[2] + a[3], d = a[1] - a[4], e = a[2] - a[3];
  const Pair<R> u = a[0] + scaled(p, c1) + scaled(q, c2), v = a[0] + scaled(p, c2) + scaled(q, c1);
  const Pair<R> x = minusI(scaled(d, s1) + scaled(e, s2)), y = minusI(scaled(d, s2) - scaled(e, s1));
  b[0] = a[0] + p + q;
  b[1] = u + x;
  b[4] = u - x;
  b[2] = v + y;
  b[3] = v - y;
}

// One pass of Stockham's transform: length n still to do, s done side by side.
template <class R, int P>
void pass(Index n, Index s, const R* roots, const Pair<R>* x, Pair<R>* y) {
  const Index m = n / P;
  for (Index q = 0; q < m; ++q)
#pragma GCC unroll 1
    for (Index t = 0; t < s; ++t) {
      Pair<R> a[P], b[P];
#pragma GCC unroll 5
      for (int k = 0; k < P; ++k) a[k] = x[t + s * (q + m * k)];
      butterfly<R>(a, b);
      Pair<R>* o = y + t + s * P * q;
      o[0] = b[0];
#pragma GCC unroll 5
      for (int k = 1; k < P; ++k) o[s * k] = q ? turned<R>(b[k], roots + 2 * q * k * s) : b[k];
    }
}

// The numbers i and i + W/2 - 1 of W lines, as the vectors split() takes.
inline void turn(__m256d a, __m256d b, __m256d& x, __m256d& y) { x = _mm256_permute2f128_pd(a, b, 0x20); y = _mm256_permute2f128_pd(a, b, 0x31); }
void lines(const double* p, Index apart, __m256d (*z)[2]) {       // 4 lines, 2 numbers
  for (int h = 0; h < 2; ++h) turn(load(p + 2 * h * apart), load(p + (2 * h + 1) * apart), z[0][h], z[1][h]);
}
void linesBack(double* p, Index apart, const __m256d (*z)[2]) {
  for (int h = 0; h < 2; ++h) {
    __m256d a, b;
    turn(z[0][h], z[1][h], a, b);
    store(p + 2 * h * apart, a);
    store(p + (2 * h + 1) * apart, b);
  }
}
// A complex float moves as one double: 4 x 4 of them turned.
inline void turn4(const __m256d (&a)[4], __m256d (&b)[4]) {
  const __m256d l0 = _mm256_unpacklo_pd(a[0], a[1]), h0 = _mm256_unpackhi_pd(a[0], a[1]), l1 = _mm256_unpacklo_pd(a[2], a[3]),
                h1 = _mm256_unpackhi_pd(a[2], a[3]);
  turn(l0, l1, b[0], b[2]);
  turn(h0, h1, b[1], b[3]);
}
void lines(const float* p, Index apart, __m256 (*z)[2]) {         // 8 lines, 4 numbers
  for (int h = 0; h < 2; ++h) {
    __m256d a[4], b[4];
    for (int l = 0; l < 4; ++l) a[l] = _mm256_castps_pd(load(p + (4 * h + l) * apart));
    turn4(a, b);
    for (int i = 0; i < 4; ++i) z[i][h] = _mm256_castpd_ps(b[i]);
  }
}
void linesBack(float* p, Index apart, const __m256 (*z)[2]) {
  for (int h = 0; h < 2; ++h) {
    __m256d a[4], b[4];
    for (int i = 0; i < 4; ++i) a[i] = _mm256_castps_pd(z[i][h]);
    turn4(a, b);
    for (int l = 0; l < 4; ++l) store(p + (4 * h + l) * apart, _mm256_castpd_ps(b[l]));
  }
}

// W lines of n numbers in x; the result is in the returned one of x and y.
template <class R>
Pair<R>* transform(const FftPlan<R>& plan, Pair<R>* x, Pair<R>* y) {
  Index n = plan.n, s = 1;
  for (int f = 0; f < plan.passes; ++f) {
    const int p = plan.factor[f];
    if (p == 4) pass<R, 4>(n, s, plan.roots, x, y);
    else if (p == 2) pass<R, 2>(n, s, plan.roots, x, y);
    else if (p == 3) pass<R, 3>(n, s, plan.roots, x, y);
    else pass<R, 5>(n, s, plan.roots, x, y);
    n /= p;
    s *= p;
    Pair<R>* t = x;
    x = y;
    y = t;
  }
  return x;
}

// `count` lines, neighbours `apart` reals from each other, numbers of a line
// `step` reals. The backward transform is the forward one with the real and
// imaginary parts exchanged.
template <class R>
void someLines(const FftPlan<R>& plan, Index count, Index apart, Index step, bool forward, R* f, R factor) {
  using V = typename Vec<R>::V;
  constexpr Index W = kWidth<R>, H = W / 2;
  static_assert(2 * FftPlan<R>::kMost * Index(sizeof(Pair<R>)) <= kWork, "work space");
  const Index n = plan.n;
  Pair<R>* x = reinterpret_cast<Pair<R>*>(work<R>());
  const V g = all(factor);
  const auto put = [forward](V a, V b, Pair<R>& p) { if (forward) split(a, b, p.r, p.i); else split(a, b, p.i, p.r); };
  const auto get = [forward, g](const Pair<R>& p, V& a, V& b) { if (forward) join(p.r * g, p.i * g, a, b); else join(p.i * g, p.r * g, a, b); };
  for (Index c = 0; c < count; c += W, f += W * apart) {
    if (count - c < W) {                      // the rest, padded with empty lines
      const Index rest = count - c;
      for (Index i = 0; i < n; ++i) {
        R t[2 * W] = {};
        for (Index l = 0; l < rest; ++l) { t[2 * l] = f[l * apart + i * step]; t[2 * l + 1] = f[l * apart + i * step + 1]; }
        put(load(t), load(t + W), x[i]);
      }
      const Pair<R>* z = transform<R>(plan, x, x + n);
      for (Index i = 0; i < n; ++i) {
        V a, b;
        R t[2 * W];
        get(z[i], a, b);
        store(t, a);
        store(t + W, b);
        for (Index l = 0; l < rest; ++l) { f[l * apart + i * step] = t[2 * l]; f[l * apart + i * step + 1] = t[2 * l + 1]; }
      }
    } else if (apart == 2) {                  // neighbours in memory
      for (Index i = 0; i < n; ++i) put(load(f + i * step), load(f + i * step + W), x[i]);
      const Pair<R>* z = transform<R>(plan, x, x + n);
      for (Index i = 0; i < n; ++i) {
        V a, b;
        get(z[i], a, b);
        store(f + i * step, a);
        store(f + i * step + W, b);
      }
    } else {                                  // step 2: each line without gaps
      V t[H][2];
      Index i = 0;
      for (; i + H <= n; i += H) {
        lines(f + 2 * i, apart, t);
        for (Index h = 0; h < H; ++h) put(t[h][0], t[h][1], x[i + h]);
      }
      for (; i < n; ++i) {
        R q[2 * W];
        for (Index l = 0; l < W; ++l) { q[2 * l] = f[l * apart + 2 * i]; q[2 * l + 1] = f[l * apart + 2 * i + 1]; }
        put(load(q), load(q + W), x[i]);
      }
      const Pair<R>* z = transform<R>(plan, x, x + n);
      for (i = 0; i + H <= n; i += H) {
        for (Index h = 0; h < H; ++h) get(z[i + h], t[h][0], t[h][1]);
        linesBack(f + 2 * i, apart, t);
      }
      for (; i < n; ++i) {
        V a, b;
        R q[2 * W];
        get(z[i], a, b);
        store(q, a);
        store(q + W, b);
        for (Index l = 0; l < W; ++l) { f[l * apart + 2 * i] = q[2 * l]; f[l * apart + 2 * i + 1] = q[2 * l + 1]; }
      }
    }
  }
}

template <class R>
void fftLines(const FftPlan<R>& plan, const std::size_t size[3], const Index stride[3], int axis, bool forward, std::complex<R>* f_, R factor) {
  R* f = reinterpret_cast<R*>(f_);
  const Index bytes = sizeof(R), a = stride[0] / bytes, b = stride[1] / bytes, c = stride[2] / bytes;
  const Index n0 = static_cast<Index>(size[0]), n1 = static_cast<Index>(size[1]), n2 = static_cast<Index>(size[2]);
  if (axis == 0) for (Index j = 0; j < n1; ++j) someLines<R>(plan, n2, c, a, forward, f + j * b, factor);
  else if (axis == 1) for (Index i = 0; i < n0; ++i) someLines<R>(plan, n2, c, b, forward, f + i * a, factor);
  else for (Index i = 0; i < n0; ++i) someLines<R>(plan, n1, b, c, forward, f + i * a, factor);
}

}  // namespace

const KernelsAvx2<double> kernelsAvx2Double = {adjointTimes<double>, times<double>, addTimes<double>, fftLines<double>};
const KernelsAvx2<float> kernelsAvx2Single = {adjointTimes<float>, times<float>, addTimes<float>, fftLines<float>};

}  // namespace pw
