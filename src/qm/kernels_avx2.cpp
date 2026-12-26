// Compiled with -mavx2 -mfma; see kernels.hpp for what may not be included.
#include <immintrin.h>
#include "kernels.hpp"

namespace qm {
#define VW 4
#include "kernels_body.inc"

namespace {

typedef float W __attribute__((vector_size(32)));
inline W load(const float* p) { return _mm256_loadu_ps(p); }
inline void store(float* p, W v) { _mm256_storeu_ps(p, v); }
inline W all(float x) { return _mm256_set1_ps(x); }

constexpr int NR = 6, KC = 256, MC = 128, NC = 96;

// C(MR x 6) += a b over kc, a and b packed; MR is two vectors.
template <class Real>
void micro(int kc, const Real* a, const Real* b, Real* C, long long ldc) {
  using T = decltype(load(a));
  constexpr int w = sizeof(T) / sizeof(Real);
  T c0[NR], c1[NR];
  for (int j = 0; j < NR; ++j) c0[j] = c1[j] = T{};
#pragma GCC unroll 1
  for (int l = 0; l < kc; ++l, a += 2 * w, b += NR) {
    const T a0 = load(a), a1 = load(a + w);
#pragma GCC unroll 6
    for (int j = 0; j < NR; ++j) {
      const T bj = all(b[j]);
      c0[j] += a0 * bj;
      c1[j] += a1 * bj;
    }
  }
#pragma GCC unroll 6
  for (int j = 0; j < NR; ++j) {
    store(C + ldc * j, load(C + ldc * j) + c0[j]);
    store(C + ldc * j + w, load(C + ldc * j + w) + c1[j]);
  }
}

// q[4 l + stride..]: the l-th elements of four columns side by side.
void pack4(int kc, const double* c, long long ld, double* q, int stride) {
  int l = 0;
  for (; l + 4 <= kc; l += 4) {
    const __m256d a = _mm256_loadu_pd(c + l), b = _mm256_loadu_pd(c + ld + l), d = _mm256_loadu_pd(c + 2 * ld + l),
                  e = _mm256_loadu_pd(c + 3 * ld + l);
    const __m256d ab0 = _mm256_unpacklo_pd(a, b), ab1 = _mm256_unpackhi_pd(a, b), de0 = _mm256_unpacklo_pd(d, e),
                  de1 = _mm256_unpackhi_pd(d, e);
    _mm256_storeu_pd(q + l * stride, _mm256_permute2f128_pd(ab0, de0, 0x20));
    _mm256_storeu_pd(q + (l + 1) * stride, _mm256_permute2f128_pd(ab1, de1, 0x20));
    _mm256_storeu_pd(q + (l + 2) * stride, _mm256_permute2f128_pd(ab0, de0, 0x31));
    _mm256_storeu_pd(q + (l + 3) * stride, _mm256_permute2f128_pd(ab1, de1, 0x31));
  }
  for (; l < kc; ++l)
    for (int p = 0; p < 4; ++p) q[l * stride + p] = c[l + p * ld];
}

void pack4(int kc, const float* c, long long ld, float* q, int stride) {
  int l = 0;
  for (; l + 4 <= kc; l += 4) {
    __m128 a = _mm_loadu_ps(c + l), b = _mm_loadu_ps(c + ld + l), d = _mm_loadu_ps(c + 2 * ld + l), e = _mm_loadu_ps(c + 3 * ld + l);
    _MM_TRANSPOSE4_PS(a, b, d, e);
    _mm_storeu_ps(q + l * stride, a);
    _mm_storeu_ps(q + (l + 1) * stride, b);
    _mm_storeu_ps(q + (l + 2) * stride, d);
    _mm_storeu_ps(q + (l + 3) * stride, e);
  }
  for (; l < kc; ++l)
    for (int p = 0; p < 4; ++p) q[l * stride + p] = c[l + p * ld];
}

template <class Real>
void gemm(int trans, int m, int n, int k, const Real* A, int lda_, const Real* B, int ldb_, Real* C, int ldc_) {
  const long long lda = lda_, ldb = ldb_, ldc = ldc_;
  constexpr int MR = 64 / sizeof(Real);
  static thread_local Real pa[MC * KC], pb[NC * KC];
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < m; ++i) C[i + ldc * j] = 0;
  for (int l0 = 0; l0 < k; l0 += KC) {
    const int kc = k - l0 < KC ? k - l0 : KC;
    for (int j0 = 0; j0 < n; j0 += NC) {
      const int nc = n - j0 < NC ? n - j0 : NC;
      for (int j = 0; j < nc; j += NR)
        if (j + NR <= nc) {
          Real* q = pb + static_cast<long long>(j) * kc;
          const Real* c = B + l0 + ldb * (j0 + j);
          pack4(kc, c, ldb, q, NR);
          for (int l = 0; l < kc; ++l) { q[l * NR + 4] = c[l + 4 * ldb]; q[l * NR + 5] = c[l + 5 * ldb]; }
        } else for (int l = 0; l < kc; ++l)
          for (int q = 0; q < NR; ++q) pb[static_cast<long long>(j) * kc + l * NR + q] = j + q < nc ? B[l0 + l + ldb * (j0 + j + q)] : 0.0;
      for (int i0 = 0; i0 < m; i0 += MC) {
        const int mc = m - i0 < MC ? m - i0 : MC;
        for (int i = 0; i < mc; i += MR) {
          Real* q = pa + static_cast<long long>(i) * kc;
          const int mr = mc - i < MR ? mc - i : MR;
          if (mr == MR && trans) {
            for (int p = 0; p < MR; p += 4) pack4(kc, A + l0 + lda * (i0 + i + p), lda, q + p, MR);
          } else if (mr == MR) {
            const Real* a = A + i0 + i + lda * l0;
            for (int l = 0; l < kc; ++l, a += lda) { store(q + l * MR, load(a)); store(q + l * MR + MR / 2, load(a + MR / 2)); }
          } else for (int l = 0; l < kc; ++l)
            for (int p = 0; p < MR; ++p)
              q[l * MR + p] = p >= mr ? 0.0 : trans ? A[l0 + l + lda * (i0 + i + p)] : A[i0 + i + p + lda * (l0 + l)];
        }
        for (int j = 0; j < nc; j += NR)
          for (int i = 0; i < mc; i += MR) {
            const int mr = mc - i < MR ? mc - i : MR, nr = nc - j < NR ? nc - j : NR;
            const Real *a = pa + static_cast<long long>(i) * kc, *b = pb + static_cast<long long>(j) * kc;
            Real* c = C + i0 + i + ldc * (j0 + j);
            if (mr == MR && nr == NR) { micro(kc, a, b, c, ldc); continue; }
            Real t[MR * NR] = {0};
            micro(kc, a, b, t, MR);
            for (int q = 0; q < nr; ++q)
              for (int p = 0; p < mr; ++p) c[p + ldc * q] += t[p + MR * q];
          }
      }
    }
  }
}

}  // namespace

const Kernels kernels_avx2 = {"avx2", gemm<double>, gemm<float>, gauss, radial, terms, axpy, rowdots, combine, jk8, jk1};

}  // namespace qm
