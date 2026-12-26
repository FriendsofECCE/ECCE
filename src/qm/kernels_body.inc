// Included by kernels_base.cpp and kernels_avx2.cpp; see kernels.hpp.
// VW: doubles per vector.  No standard headers with inline code in here.
namespace {

typedef double V __attribute__((vector_size(8 * VW)));
typedef long long VI __attribute__((vector_size(8 * VW)));
typedef double VU __attribute__((vector_size(8 * VW), aligned(8), may_alias));

inline V load(const double* p) { return *reinterpret_cast<const VU*>(p); }
inline void store(double* p, V v) { *reinterpret_cast<VU*>(p) = v; }
inline V all(double x) { return x - V{}; }  // x - 0 folds to a broadcast, 0 + x does not

void gauss(int n, double a, const double* r2, double* e) {
  // exp(x) = 2^k exp(r), |r| <= ln2/2, Taylor to r^13 (relative error < 1e-16)
  static const double c[14] = {1.0, 1.0, 1.0 / 2, 1.0 / 6, 1.0 / 24, 1.0 / 120, 1.0 / 720, 1.0 / 5040, 1.0 / 40320,
                               1.0 / 362880, 1.0 / 3628800, 1.0 / 39916800, 1.0 / 479001600, 1.0 / 6227020800.0};
  const V magic = all(6755399441055744.0);  // 1.5 * 2^52: the low bits of the sum are the rounded value
  for (int i = 0; i < n; i += VW) {
    const V x = -a * load(r2 + i);
    const VI live = (VI)(x > -700.0);  // below, the result is 0
    const V xx = (V)((VI)x & live);
    const V t = xx * 1.4426950408889634 + magic, k = t - magic;
    const V r = (xx - k * 6.93147180369123816490e-01) - k * 1.90821492927058770002e-10;
    V p = all(c[13]);
    for (int j = 12; j >= 0; --j) p = p * r + c[j];
    const VI scale = (((VI)t - (VI)magic) + 1023) << 52;
    store(e + i, (V)((VI)(p * (V)scale) & live));
  }
}

void radial(int n, int np, const double* a, const double* c, const double* const* e, double f, const double* r2,
            double ext2, int nder, double* const* R) {
  for (int i = 0; i < n; i += VW) {
    const VI in = (VI)(load(r2 + i) <= ext2);
    V s[4] = {V{}, V{}, V{}, V{}};
    for (int p = 0; p < np; ++p) {
      V t = (f * c[p]) * load(e[p] + i);
      s[0] += t;
      for (int m = 1; m <= nder; ++m) { t *= -a[p]; s[m] += t; }
    }
    for (int m = 0; m <= nder; ++m) store(R[m] + i, (V)((VI)s[m] & in));
  }
}

void terms(int n, int nt, const Kernels::Term* t, double* __restrict out) {
  for (int k = 0; k < nt; ++k) {
    const double c = t[k].c;
    const double *__restrict x = t[k].x, *__restrict y = t[k].y, *__restrict z = t[k].z, *__restrict r = t[k].r;
    for (int i = 0; i < n; ++i) out[i] += c * x[i] * y[i] * z[i] * r[i];
  }
}

void axpy(int n, double c, const double* __restrict x, double* __restrict y) {
  for (int i = 0; i < n; ++i) y[i] += c * x[i];
}

void rowdots(int n, int nl, const double* u, int np, const double* const* p, double* const* out) {
  for (int k = 0; k < np; ++k)
    for (int g = 0; g < n; ++g) out[k][g] = 0;
  for (int g0 = 0; g0 < n; g0 += 2 * VW) {
    if (g0 + 2 * VW > n) {
      for (int k = 0; k < np; ++k)
        for (int m = 0; m < nl; ++m)
          for (int g = g0; g < n; ++g) out[k][g] += u[g + static_cast<long>(n) * m] * p[k][g + static_cast<long>(n) * m];
      break;
    }
    V s0[4] = {V{}, V{}, V{}, V{}}, s1[4] = {V{}, V{}, V{}, V{}};
    for (int m = 0; m < nl; ++m) {
      const long o = g0 + static_cast<long>(n) * m;
      const V a = load(u + o), b = load(u + o + VW);
      for (int k = 0; k < np; ++k) { s0[k] += a * load(p[k] + o); s1[k] += b * load(p[k] + o + VW); }
    }
    for (int k = 0; k < np; ++k) { store(out[k] + g0, s0[k]); store(out[k] + g0 + VW, s1[k]); }
  }
}

void combine(int n, int nl, int np, const double* const* p, const double* const* a, double* __restrict out) {
  for (int m = 0; m < nl; ++m) {
    const long o = static_cast<long>(n) * m;
    double* __restrict q = out + o;
    const double *__restrict p0 = p[0] + o, *__restrict a0 = a[0];
    if (np == 4) {
      const double *__restrict p1 = p[1] + o, *__restrict p2 = p[2] + o, *__restrict p3 = p[3] + o;
      const double *__restrict a1 = a[1], *__restrict a2 = a[2], *__restrict a3 = a[3];
      for (int g = 0; g < n; ++g) q[g] = a0[g] * p0[g] + a1[g] * p1[g] + a2[g] * p2[g] + a3[g] * p3[g];
    } else {
      for (int g = 0; g < n; ++g) q[g] = a0[g] * p0[g];
      for (int k = 1; k < np; ++k) {
        const double *__restrict pk = p[k] + o, *__restrict ak = a[k];
        for (int g = 0; g < n; ++g) q[g] += ak[g] * pk[g];
      }
    }
  }
}

void jk8(long ij, const int* pi, const int* pj, const double* row, int n, const double* D, double* J, double* K) {
  const long i = pi[ij], j = pj[ij], n8 = 8L * n;
  const double *Di = D + i * n8, *Dj = D + j * n8, *Dij = Di + 8 * j;
  double *Jij = J + i * n8 + 8 * j, *Ki = K ? K + i * n8 : nullptr, *Kj = K ? K + j * n8 : nullptr;
  for (long kl = 0; kl <= ij; ++kl) {
    double v = row[kl];
    if (v == 0.0) continue;
    const long k = pi[kl], l = pj[kl];
    if (i == j) v *= 0.5;
    if (k == l) v *= 0.5;
    if (ij == kl) v *= 0.5;
    const double *Dkl = D + k * n8 + 8 * l;
    double* Jkl = J + k * n8 + 8 * l;
    const double w = 2.0 * v;
    for (int d = 0; d < 8; d += VW) {
      store(Jij + d, load(Jij + d) + w * load(Dkl + d));
      store(Jkl + d, load(Jkl + d) + w * load(Dij + d));
    }
    if (!K) continue;
    for (int d = 0; d < 8; d += VW) {
      store(Ki + 8 * k + d, load(Ki + 8 * k + d) + v * load(Dj + 8 * l + d));
      store(Kj + 8 * k + d, load(Kj + 8 * k + d) + v * load(Di + 8 * l + d));
      store(Ki + 8 * l + d, load(Ki + 8 * l + d) + v * load(Dj + 8 * k + d));
      store(Kj + 8 * l + d, load(Kj + 8 * l + d) + v * load(Di + 8 * k + d));
    }
  }
}

void jk1(int i, int j, const double* row, int n, const double* D, double* J, double* K) {
  const long long N = n;
  const double *Di = D + N * i, *Dj = D + N * j;
  const double wij = i == j ? 0.5 : 1.0, dij = 2.0 * wij * Di[j];
  double jij = 0;
  for (int k = 0; k <= i; ++k) {
    const int len = k < i ? k + 1 : j + 1;
    const double* v = row;
    row += len;
    const double* Dk = D + N * k;
    double* Jk = J + N * k;
    double *Ki = K ? K + N * i : nullptr, *Kj = K ? K + N * j : nullptr;
    const double djk = wij * Dj[k], dik = wij * Di[k];
    V a = V{}, b = V{}, c = V{};
    int l = 0;
    // the last element is k = l or (kl) = (ij), which count half
    for (; l + VW < len; l += VW) {
      const V x = load(v + l);
      a += x * load(Dk + l);
      store(Jk + l, load(Jk + l) + dij * x);
      if (!K) continue;
      b += x * load(Dj + l);
      c += x * load(Di + l);
      store(Ki + l, load(Ki + l) + djk * x);
      store(Kj + l, load(Kj + l) + dik * x);
    }
    double sa = 0, sb = 0, sc = 0;
    for (int q = 0; q < VW; ++q) { sa += a[q]; sb += b[q]; sc += c[q]; }
    for (; l < len; ++l) {
      double x = v[l];
      if (l == k) x *= 0.5;
      if (k == i && l == j) x *= 0.5;
      sa += x * Dk[l];
      Jk[l] += dij * x;
      if (!K) continue;
      sb += x * Dj[l];
      sc += x * Di[l];
      Ki[l] += djk * x;
      Kj[l] += dik * x;
    }
    jij += sa;
    if (K) { Ki[k] += wij * sb; Kj[k] += wij * sc; }
  }
  J[j + N * i] += 2.0 * wij * jij;
}

}  // namespace
