// Compiled with -mavx2 -mfma; see kernels.hpp for what may not be included.
#include "kernels.hpp"

namespace eccml {
#include "kernels_body.inc"

namespace {

template <class Real> struct Vec;
template <> struct Vec<double> {
  typedef double V __attribute__((vector_size(32)));
  typedef double U __attribute__((vector_size(32), aligned(8), may_alias));
};
template <> struct Vec<float> {
  typedef float V __attribute__((vector_size(32)));
  typedef float U __attribute__((vector_size(32), aligned(4), may_alias));
};

// Y += A X for NV vectors of rows and NR columns.
template <class Real, int NV, int NR>
void tile(int k, const Real* A, long long lda, const Real* X, long long ldx, Real* Y, long long ldy) {
  typedef typename Vec<Real>::V V;
  typedef typename Vec<Real>::U U;
  constexpr int VW = 32 / sizeof(Real);
  V s[NR][NV];
#pragma GCC unroll 4
  for (int j = 0; j < NR; ++j)
#pragma GCC unroll 3
    for (int v = 0; v < NV; ++v) s[j][v] = *reinterpret_cast<const U*>(Y + j * ldy + v * VW);
#pragma GCC unroll 1
  for (int l = 0; l < k; ++l, A += lda) {
    V a[NV];
#pragma GCC unroll 3
    for (int v = 0; v < NV; ++v) a[v] = *reinterpret_cast<const U*>(A + v * VW);
    __builtin_prefetch(A + NV * VW);
    __builtin_prefetch(A + (NV + 2) * VW);
#pragma GCC unroll 4
    for (int j = 0; j < NR; ++j) {
      const V x = X[l + j * ldx] - V{};
#pragma GCC unroll 3
      for (int v = 0; v < NV; ++v) s[j][v] += a[v] * x;
    }
  }
#pragma GCC unroll 4
  for (int j = 0; j < NR; ++j)
#pragma GCC unroll 3
    for (int v = 0; v < NV; ++v) *reinterpret_cast<U*>(Y + j * ldy + v * VW) = s[j][v];
}

template <class Real, int NR>
void columns(int m, int k, const Real* A, long long lda, const Real* X, long long ldx, Real* Y, long long ldy) {
  constexpr int VW = 32 / sizeof(Real);
  int i = 0;
  for (; i + 3 * VW <= m; i += 3 * VW) tile<Real, 3, NR>(k, A + i, lda, X, ldx, Y + i, ldy);
  for (; i + VW <= m; i += VW) tile<Real, 1, NR>(k, A + i, lda, X, ldx, Y + i, ldy);
  for (; i < m; ++i)
    for (int j = 0; j < NR; ++j) {
      Real s = 0;
      for (int l = 0; l < k; ++l) s += A[i + l * lda] * X[l + j * ldx];
      Y[i + j * ldy] += s;
    }
}

// Y(MR x NR) += A^T X: scalar products of columns.
template <class Real, int MR, int NR>
void dots(int k, const Real* A, long long lda, const Real* X, long long ldx, Real* Y, long long ldy) {
  typedef typename Vec<Real>::V V;
  typedef typename Vec<Real>::U U;
  constexpr int VW = 32 / sizeof(Real);
  V s[NR][MR];
#pragma GCC unroll 3
  for (int j = 0; j < NR; ++j)
#pragma GCC unroll 4
    for (int i = 0; i < MR; ++i) s[j][i] = V{};
  int l = 0;
#pragma GCC unroll 1
  for (; l + VW <= k; l += VW) {
    V a[MR];
#pragma GCC unroll 4
    for (int i = 0; i < MR; ++i) a[i] = *reinterpret_cast<const U*>(A + i * lda + l);
#pragma GCC unroll 3
    for (int j = 0; j < NR; ++j) {
      const V x = *reinterpret_cast<const U*>(X + j * ldx + l);
#pragma GCC unroll 4
      for (int i = 0; i < MR; ++i) s[j][i] += a[i] * x;
    }
  }
  for (int j = 0; j < NR; ++j)
    for (int i = 0; i < MR; ++i) {
      Real t = 0;
      for (int v = 0; v < VW; ++v) t += s[j][i][v];
      for (int q = l; q < k; ++q) t += A[i * lda + q] * X[j * ldx + q];
      Y[i + j * ldy] += t;
    }
}

template <class Real, int NR>
void rowsOfDots(int m, int k, const Real* A, long long lda, const Real* X, long long ldx, Real* Y, long long ldy) {
  int i = 0;
  for (; i + 4 <= m; i += 4) dots<Real, 4, NR>(k, A + i * lda, lda, X, ldx, Y + i, ldy);
  for (; i < m; ++i) dots<Real, 1, NR>(k, A + i * lda, lda, X, ldx, Y + i, ldy);
}

// No packing: the right-hand sides are few columns, so blocks of A that fit
// the first cache are enough.
template <class Real>
void gemm(int trans, int m, int n, int k, const Real* A, int lda_, const Real* X, int ldx_, Real* Y, int ldy_) {
  const long long lda = lda_, ldx = ldx_, ldy = ldy_;
  if (trans) {
    constexpr int KC = 256, MC = 16;
    for (int l = 0; l < k; l += KC) {
      const int kc = k - l < KC ? k - l : KC;
      for (int i = 0; i < m; i += MC) {
        const int mc = m - i < MC ? m - i : MC;
        const Real* a = A + l + i * lda;
        int j = 0;
        for (; j + 3 <= n; j += 3) rowsOfDots<Real, 3>(mc, kc, a, lda, X + l + j * ldx, ldx, Y + i + j * ldy, ldy);
        if (n - j == 2) rowsOfDots<Real, 2>(mc, kc, a, lda, X + l + j * ldx, ldx, Y + i + j * ldy, ldy);
        else if (n - j == 1) rowsOfDots<Real, 1>(mc, kc, a, lda, X + l + j * ldx, ldx, Y + i + j * ldy, ldy);
      }
    }
    return;
  }
  constexpr int KC = 32, MC = 192;
  for (int i = 0; i < m; i += MC) {
    const int mc = m - i < MC ? m - i : MC;
    for (int l = 0; l < k; l += KC) {
      const int kc = k - l < KC ? k - l : KC;
      const Real* a = A + i + l * lda;
      int j = 0;
      for (; j + 4 <= n; j += 4) columns<Real, 4>(mc, kc, a, lda, X + l + j * ldx, ldx, Y + i + j * ldy, ldy);
      const Real* x = X + l + j * ldx;
      Real* y = Y + i + j * ldy;
      if (n - j == 3) columns<Real, 3>(mc, kc, a, lda, x, ldx, y, ldy);
      else if (n - j == 2) columns<Real, 2>(mc, kc, a, lda, x, ldx, y, ldy);
      else if (n - j == 1) columns<Real, 1>(mc, kc, a, lda, x, ldx, y, ldy);
    }
  }
}

}  // namespace

const Kernels<float> kernelsAvx2F = {"avx2", gemm<float>, gather<float>, gatherBack<float>, contract<float>, contractBack<float>};
const Kernels<double> kernelsAvx2D = {"avx2", gemm<double>, gather<double>, gatherBack<double>, contract<double>, contractBack<double>};

}  // namespace eccml
