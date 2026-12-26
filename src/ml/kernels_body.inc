// Included by kernels_base.cpp and kernels_avx2.cpp; see kernels.hpp.
// No standard headers with inline code in here.
namespace {

template <class Real>
void gather(int C, int np, const typename Kernels<Real>::Path* paths, const Real* x, const Real* y, const Real* R, Real* A) {
  for (int k = 0; k < np; ++k) {
    const auto& p = paths[k];
    Real g[7][7] = {};
    for (int i = 0; i < p.nTerms; ++i) { const auto& t = p.terms[i]; g[t.m3][t.m1] += t.c * y[p.l2 * p.l2 + t.m2]; }
    const Real* w = R + p.weight * C;
    const Real* f = x + p.l1 * p.l1 * C;
    for (int c3 = 0; c3 <= 2 * p.l3; ++c3) {
      Real* a = A + (p.column + c3) * C;
      for (int c1 = 0; c1 <= 2 * p.l1; ++c1) {
        const Real q = g[c3][c1];
        if (q == 0) continue;
        const Real* fc = f + c1 * C;
#pragma omp simd
        for (int c = 0; c < C; ++c) a[c] += q * w[c] * fc[c];
      }
    }
  }
}

template <class Real>
void gatherBack(int C, int np, const typename Kernels<Real>::Path* paths, const Real* x, const Real* y, const Real* R,
                const Real* dA, Real* dR, Real* dy, Real* dx) {
  Real wf[kMaxChannels], u[kMaxChannels];
  for (int k = 0; k < np; ++k) {
    const auto& p = paths[k];
    Real g[7][7] = {}, h[7][7] = {};
    bool used[7][7] = {};
    for (int i = 0; i < p.nTerms; ++i) {
      const auto& t = p.terms[i];
      g[t.m3][t.m1] += t.c * y[p.l2 * p.l2 + t.m2];
      used[t.m3][t.m1] = true;
    }
    const Real* w = R + p.weight * C;
    Real* dw = dR + p.weight * C;
    for (int c1 = 0; c1 <= 2 * p.l1; ++c1) {
      const Real* f = x + (p.l1 * p.l1 + c1) * C;
#pragma omp simd
      for (int c = 0; c < C; ++c) { wf[c] = w[c] * f[c]; u[c] = 0; }
      for (int c3 = 0; c3 <= 2 * p.l3; ++c3) {
        if (!used[c3][c1]) continue;
        const Real* a = dA + (p.column + c3) * C;
        const Real q = g[c3][c1];
        Real sum = 0;
#pragma omp simd reduction(+ : sum)
        for (int c = 0; c < C; ++c) { sum += a[c] * wf[c]; u[c] += q * a[c]; }
        h[c3][c1] = sum;
      }
#pragma omp simd
      for (int c = 0; c < C; ++c) dw[c] += u[c] * f[c];
      if (dx) {
        Real* d = dx + (p.l1 * p.l1 + c1) * C;
#pragma omp simd
        for (int c = 0; c < C; ++c) d[c] += u[c] * w[c];
      }
    }
    for (int i = 0; i < p.nTerms; ++i) { const auto& t = p.terms[i]; dy[p.l2 * p.l2 + t.m2] += t.c * h[t.m3][t.m1]; }
  }
}

template <class Real>
void contract(int C, int nm, const typename Kernels<Real>::Mono* monos, const Real* coef, const Real* x, Real* B) {
  Real pair[kMaxChannels], prod[kMaxChannels];
  int a = -1, b = -2;
  for (int i = 0; i < nm; ++i) {
    const auto& q = monos[i];
    if (q.a != a || q.b != b) {
      a = q.a; b = q.b;
      const Real *xa = x + a * C, *xb = x + (b < 0 ? 0 : b) * C;
      if (b < 0) {
#pragma omp simd
        for (int c = 0; c < C; ++c) pair[c] = xa[c];
      } else {
#pragma omp simd
        for (int c = 0; c < C; ++c) pair[c] = xa[c] * xb[c];
      }
    }
    const Real* p = pair;
    if (q.c >= 0) {
      const Real* xc = x + q.c * C;
#pragma omp simd
      for (int c = 0; c < C; ++c) prod[c] = pair[c] * xc[c];
      p = prod;
    }
    for (int k = 0; k < q.n; ++k) {
      const Real* w = coef + static_cast<long long>(q.first + k) * C;
      Real* o = B + q.lm[k] * C;
#pragma omp simd
      for (int c = 0; c < C; ++c) o[c] += w[c] * p[c];
    }
  }
}

template <class Real>
void contractBack(int C, int nm, const typename Kernels<Real>::Mono* monos, const Real* coef, const Real* x, const Real* dB, Real* dx) {
  Real v[kMaxChannels];
  for (int i = 0; i < nm; ++i) {
    const auto& q = monos[i];
    for (int k = 0; k < q.n; ++k) {
      const Real *w = coef + static_cast<long long>(q.first + k) * C, *d = dB + q.lm[k] * C;
      if (k == 0) {
#pragma omp simd
        for (int c = 0; c < C; ++c) v[c] = w[c] * d[c];
      } else {
#pragma omp simd
        for (int c = 0; c < C; ++c) v[c] += w[c] * d[c];
      }
    }
    const int ib = q.b < 0 ? 0 : q.b, ic = q.c < 0 ? 0 : q.c;
    const Real *a = x + q.a * C, *b = x + ib * C, *c = x + ic * C;
    Real *da = dx + q.a * C, *db = dx + ib * C, *dc = dx + ic * C;
    // One loop per factor: da, db and dc may be the same column.
    if (q.b < 0) {
#pragma omp simd
      for (int k = 0; k < C; ++k) da[k] += v[k];
    } else if (q.c < 0) {
#pragma omp simd
      for (int k = 0; k < C; ++k) da[k] += v[k] * b[k];
#pragma omp simd
      for (int k = 0; k < C; ++k) db[k] += v[k] * a[k];
    } else {
#pragma omp simd
      for (int k = 0; k < C; ++k) da[k] += v[k] * b[k] * c[k];
#pragma omp simd
      for (int k = 0; k < C; ++k) db[k] += v[k] * a[k] * c[k];
#pragma omp simd
      for (int k = 0; k < C; ++k) dc[k] += v[k] * a[k] * b[k];
    }
  }
}

}  // namespace
